#include "texture.h"
#include "../../exception/exception.h"
#include <stdlib.h>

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
} headerTGA;

// swizzles bytes from TGA format to texture format
static void swizzle(uint8_t* src, uint8_t* target, int bpp, int i) {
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

// imports a texture in TGA format
int textureDecode(texture* tex, FILE* file) {
	fseek(file, 0, SEEK_SET);

	// read header
	headerTGA head;
	if (fread(&head, sizeof head, 1, file) != 1) return 0;

	// validate header (ignore orientation)
	if ((head.imageType != 2 && head.imageType != 10)
	|| head.colorMapType != 0
	|| (head.pixelDepth != 24 && head.pixelDepth != 32)
	|| head.width == 0
	|| head.height == 0
	|| (head.imageDescriptor & 0xC0) != 0) {
		logEvent(ERROR, IO, "TGA header invalid");
		return 0;
	}

	// skip
	fseek(file, head.idLength, SEEK_CUR);

	// get size to allocate
	size_t bpp = head.pixelDepth / 8;
	size_t pixels = (size_t)head.width * head.height;

	if (pixels > SIZE_MAX / 4) {
		logEvent(ERROR, IO, "TGA image too large");
		return 0;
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
			if (fread(data, bpp, 1, file) != 1) {
				free(tex->data);
				tex->data = NULL;
				logEvent(ERROR, IO, "TGA data section too short");
				return 0;
			}

			// swizzle and write
			swizzle(data, tex->data, bpp, i++);
		}

		// compressed
		if(head.imageType == 10) {
			uint8_t data[5];
			
			// read data
			if (fread(data, bpp + 1, 1, file) != 1) {
				free(tex->data);
				tex->data = NULL;
				logEvent(ERROR, IO, "TGA data section too short");
				return 0;
			}

			// extract chunk type
			int chunkType = data[0] & 0x80; // 1: RLE, 0: normal
			int reps = (data[0] & 0x7F) + 1;

			if ((size_t)reps > pixels - i) {
			    free(tex->data);
			    tex->data = NULL;
			    logEvent(ERROR, IO, "TGA packet exceeds image dimensions");
			    return 0;
			}
			
			if(chunkType) {
				// RLE
				for(int j = 0; j < reps; j++) {
					swizzle(data + 1, tex->data, bpp, i++);
				}
			} else {	
				// normal
				swizzle(data + 1, tex->data, bpp, i++);
				
				for(int j = 0; j < reps - 1; j++) {
					if (fread(data, bpp, 1, file) != 1) {
						free(tex->data);
						tex->data = NULL;
						logEvent(ERROR, IO, "TGA data section too short");
						return 0;
					}

					swizzle(data, tex->data, bpp, i++);
				}
			}
		}
	}

	// set width and height
	tex->width = head.width;
	tex->height = head.height;

	return 1;
}
