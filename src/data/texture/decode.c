#include "data/texture/texture.h" // texture, textureTable, textureFilter
#include "exception/exception.h"  // eventLog, throw, xmalloc
#include "parse/parse.h"          // bufferSlurp, whitespaceEat, stringRead
#include <limits.h>               // PATH_MAX
#include <math.h>                 // fabsf, sqrtf, sinf, cosf, tanf
#include <stdint.h>               // uint32_t, uintptr_t
#include <stdio.h>                // FILE, printf, fprintf, fopen
#include <stdlib.h>               // malloc, calloc, realloc, free, exit
#include <string.h>               // memcpy, memset, strcmp, strncpy

// size of texture file line
#define TEX_LINE_SIZ 4096

/* HDR format */

// HDR pixel
typedef struct {
    uint8_t r;
    uint8_t g;
    uint8_t b;
    uint8_t e;
} HDRpixel;

// parses an HDR information line, returns the info
char* HDRinfo(char* line, const char* key) {
    // only if key matches
    size_t keySiz = strlen(key);

    // check for the key
    if(strncmp(line, key, keySiz) != 0) return NULL;

    // check for equals 
    if(line[keySiz] != '=') {
        return NULL;
    }

    // remove trailing whitespace 
    line[strcspn(line, "\r\n")] = '\0';

    return line + keySiz + 1;
}

// parses a fixed number of floats separated by whitespace.
static int HDRfloats(char* line, float* values, size_t count) {
    // go through all found floats
    for(size_t i = 0; i < count; i++) {
        char* end;
        values[i] = strtof(line, &end);

        if(end == line || !isfinite(values[i]))
            return 0;

        line = end;
    }

    // consume whitespace and ensure end of line 
    whitespaceEat(&line);
    return *line == '\0';
}

// converts a pixel from HDR format to texture format
static void HDRconvert(HDRpixel* hdrData, float* data) {
    if(hdrData->e == 0) {
        data[0] = 0.0f;
        data[1] = 0.0f;
        data[2] = 0.0f;
        return;
    }

    float f = ldexpf(1.0f, (int)hdrData->e - 136);

    data[0] = hdrData->r * f;
    data[1] = hdrData->g * f;
    data[2] = hdrData->b * f;
}

// swizzles bytes from HDR format to texture format
static void HDRswizzle(float* src, float* target,
                       size_t pixel,
                       int size1, int size2,
                       char sign1, char sign2,
                       char axis1, char axis2) {
    // extract scanline and position in scanline 
    size_t scanline = pixel / size2;
    size_t position = pixel % size2;

    // map scanline and pixel to x/y
    size_t x = (axis1 == 'X') ? scanline : position;
    size_t y = (axis1 == 'Y') ? scanline : position;

    // extract width
    size_t width = (axis1 == 'X') ? size1 : size2;

    // apply orientation
    if(sign1 == 0 && axis1 == 'X') x = size1 - 1 - x;
    if(sign1 == 0 && axis1 == 'Y') y = size1 - 1 - y;
    if(sign2 == 0 && axis2 == 'X') x = size2 - 1 - x;
    if(sign2 == 0 && axis2 == 'Y') y = size2 - 1 - y;

    // RGB half precision floats
    size_t offset = (y * width + x) * 3;
    memcpy(target + offset, src, 3 * sizeof(float));
}

// enum for HDR record types 
typedef enum {
    HDR_RAW,
    HDR_RLE_OLD,
    HDR_RLE_NEW,
} HDRrecord;

// imports a texture in HDR format
int HDRdecode(texture* tex, FILE* file) {
    char line[TEX_LINE_SIZ];

    const char* error = NULL;
    uint8_t* channels = NULL;

    // header info
    int formatValid = 0;
    float exposure = 1.0f;
    float gamma = 1.0f;
    float colorcorr[3] = {1.0f, 1.0f, 1.0f};
    float primaries[8] = {0};

    tex->data = NULL;

    // go through header info lines
    for(;;) {
        if(!fgets(line, sizeof(line), file)) {
            error = "HDR header incomplete";
            goto fail;
        }

        // an empty line terminates the header.
        if(strcmp(line, "\n") == 0 || strcmp(line, "\r\n") == 0)
            break;

        char* value;

        // get format
        if((value = HDRinfo(line, "FORMAT"))) {
            if(strcmp(value, "32-bit_rle_rgbe") != 0) {
                error = "Unsupported HDR format";
                goto fail;
            }

            formatValid = 1;
        }

        // get exposure
        if((value = HDRinfo(line, "EXPOSURE"))) {
            float v;
            if(!HDRfloats(value, &v, 1) || v <= 0.0f) {
                error = "HDR exposure invalid";
                goto fail;
            }

            exposure *= v;
            if(!isfinite(exposure)) {
                error = "HDR exposure invalid";
                goto fail;
            }
        }

        // get gamma
        if((value = HDRinfo(line, "GAMMA"))) {
            if(!HDRfloats(value, &gamma, 1) || gamma <= 0.0f) {
                error = "HDR gamma invalid";
                goto fail;
            }
        }

        // get color collection
        if((value = HDRinfo(line, "COLORCORR"))) {
            float correction[3];

            if(!HDRfloats(value, correction, 3)) {
                error = "HDR color correction invalid";
                goto fail;
            }

            for(int i = 0; i < 3; i++) {
                colorcorr[i] *= correction[i];
                if(!isfinite(colorcorr[i])) {
                    error = "HDR color correction invalid";
                    goto fail;
                }
            }
        }

        // get primaries
        if((value = HDRinfo(line, "PRIMARIES"))) {
            if(!HDRfloats(value, primaries, 8)) {
                error = "HDR primaries invalid";
                goto fail;
            }
        }

        // other metadata fields can be safely skipped 
    }

    // ensure format is valid
    if(!formatValid) {
        error = "HDR header invalid";
        goto fail;
    }

    // get resolution string
    int size1, size2;
    char sign1, sign2;
    char axis1, axis2;
    if(fscanf(file, " %c%c %d %c%c %d",
        &sign1, &axis1, &size1,
        &sign2, &axis2, &size2) != 6) {
        error = "HDR resolution invalid";
        goto fail;
    }

    int c;
    while((c = fgetc(file)) != '\n' && c != EOF);

    if(c == EOF) {
        error = "HDR resolution line incomplete";
        goto fail;
    }

    // validate resolution string
    if((axis1 != 'X' && axis1 != 'Y') ||
       (axis2 != 'X' && axis2 != 'Y') ||
       axis1 == axis2 ||
       (sign1 != '+' && sign1 != '-') ||
       (sign2 != '+' && sign2 != '-') ||
       size1 <= 0 || size2 <= 0) {
        error = "HDR resolution invalid";
        goto fail;
    }

    sign1 = (sign1 == '+');
    sign2 = (sign2 == '+');

    // get size to allocate
    if((size_t)size1 > SIZE_MAX / (size_t)size2) {
        error = "HDR image too large";
        goto fail;
    }

    size_t pixels = (size_t)size1 * (size_t)size2;

    if(pixels > SIZE_MAX / (3 * sizeof(float)) ||
       pixels > INT_MAX) {
        error = "HDR image too large";
        goto fail;
    }

    size_t size = pixels * 3 * sizeof(float);
    tex->data = xmalloc(size);

    // read texture
    size_t i = 0;

    float previous[3];
    int previousValid = 0;

    int shift = 0;
    while(i < pixels) {
        HDRpixel hdrData;
        float data[3];

        // read data
        if(fread(&hdrData, sizeof(hdrData), 1, file) != 1) {
            error = "HDR data section too short";
            goto fail;
        }

        // extract record type
        HDRrecord recordType = HDR_RAW;
        if(hdrData.r == 0x01 &&
           hdrData.g == 0x01 &&
           hdrData.b == 0x01) {
            recordType = HDR_RLE_OLD;
        }

        if(hdrData.r == 2 &&
           hdrData.g == 2 &&
           hdrData.b < 128) {
            int width = ((int)hdrData.b << 8) | hdrData.e;

            if(width >= 8 && width <= 32767 &&
               i % size2 == 0 && width == size2) {
                recordType = HDR_RLE_NEW;
            }
        }

        // parse data
        if(recordType == HDR_RLE_NEW) {
            // RLE new style
            int width = ((int)hdrData.b << 8) | hdrData.e;

            channels = malloc(4 * (size_t)width);
            if(!channels) {
                error = "HDR new-style RLE allocation failed";
                goto fail;
            }

            for(int c = 0; c < 4; c++) {
                int p = 0;

                while(p < width) {
                    uint8_t code;

                    if(fread(&code, 1, 1, file) != 1 || code == 0) {
                        error = "HDR invalid data in new-style RLE record";
                        goto fail;
                    }

                    if(code > 128) {
                        uint8_t value;
                        int count = code - 128;

                        if(count > width - p ||
                           fread(&value, 1, 1, file) != 1) {
                            error = "HDR invalid data in new-style RLE record";
                            goto fail;
                        }

                        memset(&channels[c * width + p], value, count);
                        p += count;
                    } else {
                        int count = code;

                        if(count > width - p ||
                           fread(&channels[c * width + p], 1, count, file) != (size_t)count) {
                            error = "HDR invalid data in new-style RLE record";
                            goto fail;
                        }

                        p += count;
                    }
                }
            }

            for(int p = 0; p < width; p++) {
                HDRpixel pixel = {
                    channels[0 * width + p],
                    channels[1 * width + p],
                    channels[2 * width + p],
                    channels[3 * width + p]
                };

                float data[3];
                HDRconvert(&pixel, data);

                // write to buffer
                HDRswizzle(data, (float*)tex->data, i++,
                           size1, size2, sign1, sign2, axis1, axis2);

                memcpy(previous, data, sizeof(data));
                previousValid = 1;
            }

            free(channels);
            channels = NULL;

            shift = 0;

        } else if(recordType == HDR_RLE_OLD) {
            // RLE old style
            if(!previousValid ||
               shift >= (int)(sizeof(size_t) * 8) ||
               (size_t)hdrData.e > (SIZE_MAX >> shift) ||
               hdrData.e == 0) {
                error = "HDR old-style RLE record invalid";
                goto fail;
            }

            size_t count = (size_t)hdrData.e << shift;

            if(count > pixels - i) {
                error = "HDR old-style RLE record exceeds image dimensions";
                goto fail;
            }

            for(size_t j = 0; j < count; j++) {
                // write to buffer
                HDRswizzle(previous, (float*)tex->data, i++,
                           size1, size2, sign1, sign2, axis1, axis2);
            }

            shift += 8;

        } else if(recordType == HDR_RAW) {
            // raw
            HDRconvert(&hdrData, data);

            // write to buffer
            HDRswizzle(data, (float*)tex->data, i++,
                       size1, size2, sign1, sign2, axis1, axis2);

            memcpy(previous, data, sizeof(data));
            previousValid = 1;

            shift = 0;
        }
    }

    free(channels);

    // set width and height
    tex->width = (axis1 == 'X') ? size1 : size2;
    tex->height = (axis1 == 'Y') ? size1 : size2;

    // metadata currently parsed but not applied
    (void)exposure;
    (void)gamma;
    (void)colorcorr;
    (void)primaries;

    return 1;

fail:
    free(channels);
    free(tex->data);
    tex->data = NULL;

    if(error)
        eventLog(ERROR, IO, "%s", error);

    return 0;
}

/* TGA format */

// TGA image header
typedef struct __attribute__((packed)) {
    uint8_t idLength;
    uint8_t colorMapType;
    uint8_t imageType;

    uint16_t colorMapStart;
    uint16_t colorMapLength;
    uint8_t colorMapDepth;

    uint16_t xOrigin;
    uint16_t yOrigin;

    uint16_t width;
    uint16_t height;

    uint8_t pixelDepth;
    uint8_t imageDescriptor;
} TGAheader;

// orientation aware next index in TGA
static size_t TGAindex(
    size_t i,
    size_t width,
    size_t height,
    int topOrigin,
    int rightOrigin
) {
    size_t x = i % width;
    size_t y = i / width;

    if(rightOrigin)
        x = width - 1 - x;

    if(topOrigin)
        y = height - 1 - y;

    return y * width + x;
}

// swizzles bytes from TGA format to texture format
static void TGAswizzle(uint8_t* src, uint8_t* target, int bpp, size_t i) {
    uint8_t b = src[0];
    uint8_t g = src[1];
    uint8_t r = src[2];
    uint8_t a = (bpp == 4) ? src[3] : 255;

    // throw data in texture
    size_t idx = i * 4;
    target[idx + 0] = r;
    target[idx + 1] = g;
    target[idx + 2] = b;
    target[idx + 3] = a;
}

// enum for TGA chunk types
typedef enum {
    TGA_RAW,
    TGA_RLE
} TGAchunk;

// imports a texture in TGA format
int TGAdecode(texture* tex, FILE* file) {
    const char* error = NULL;

    tex->data = NULL;

    if(fseek(file, 0, SEEK_SET) != 0) {
        error = "TGA file seek failed";
        goto fail;
    }

    // read header
    TGAheader head;
    if(fread(&head, sizeof head, 1, file) != 1) {
        error = "TGA header too short";
        goto fail;
    }

    // validate header
    if ((head.imageType != 2 && head.imageType != 10)
    || head.colorMapType != 0
    || (head.pixelDepth != 24 && head.pixelDepth != 32)
    || head.width == 0
    || head.height == 0
    || (head.imageDescriptor & 0xC0) != 0) {
        error = "TGA header invalid";
        goto fail;
    }

    // extract orientation
    int topOrigin   = head.imageDescriptor & 0x20;
    int rightOrigin = head.imageDescriptor & 0x10;

    // skip
    if(fseek(file, head.idLength, SEEK_CUR) != 0) {
        error = "TGA image ID truncated";
        goto fail;
    }

    // get size to allocate
    size_t bpp = head.pixelDepth / 8;
    size_t pixels = (size_t)head.width * head.height;

    if (pixels > SIZE_MAX / 4) {
        error = "TGA image too large";
        goto fail;
    }

    size_t size = pixels * 4;
    tex->data = xmalloc(size);

    // read texture
    size_t i = 0;
    while(i < pixels) {
        // uncompressed
        if(head.imageType == 2) {
            uint8_t data[4];

            // read data
            if(fread(data, bpp, 1, file) != 1) {
                error = "TGA data section too short";
                goto fail;
            }

            // swizzle and write
            TGAswizzle(
                data, tex->data, bpp,
                TGAindex(i++, head.width, head.height, topOrigin, rightOrigin)
            );
        }

        // compressed
        if(head.imageType == 10) {
            uint8_t data[5];

            // read data
            if(fread(data, bpp + 1, 1, file) != 1) {
                error = "TGA data section too short";
                goto fail;
            }

            // extract chunk type
            TGAchunk chunkType = (data[0] & 0x80) ? TGA_RLE : TGA_RAW;
            int reps = (data[0] & 0x7F) + 1;

            if ((size_t)reps > pixels - i) {
                error = "TGA packet exceeds image dimensions";
                goto fail;
            }

            // parse data
            if(chunkType == TGA_RLE) {
                // RLE
                for(int j = 0; j < reps; j++) {
                    TGAswizzle(
                        data + 1, tex->data, bpp,
                        TGAindex(i++, head.width, head.height, topOrigin, rightOrigin)
                    );
                }
            } else if(chunkType == TGA_RAW) {
                // raw
                TGAswizzle(
                    data + 1, tex->data, bpp,
                    TGAindex(i++, head.width, head.height, topOrigin, rightOrigin)
                );

                for(int j = 0; j < reps - 1; j++) {
                    if(fread(data, bpp, 1, file) != 1) {
                        error = "TGA data section too short";
                        goto fail;
                    }

                    TGAswizzle(
                        data, tex->data, bpp,
                        TGAindex(i++, head.width, head.height, topOrigin, rightOrigin)
                    );
                }
            }
        }
    }

    // set width and height
    tex->width = head.width;
    tex->height = head.height;

    return 1;

fail:
    free(tex->data);
    tex->data = NULL;

    if(error)
        eventLog(ERROR, IO, "%s", error);

    return 0;
}

// decode a texture, figuring out the type
int textureDecode(texture* texture, FILE* file, int* hdr) {
    // determine file type by first ine
    char line[TEX_LINE_SIZ];
    if(!fgets(line, sizeof(line), file)) return 0;

    // reset file cursor
    fseek(file, 0, SEEK_SET);

    // call (assumed) right decoder
    if(strncmp(line, "#?RADIANCE", 10) == 0) {
        *hdr = 1;
        return HDRdecode(texture, file);
    } else {
        *hdr = 0;
        return TGAdecode(texture, file);
    }
}
