#include "argument.h"
#include <stddef.h>      // size_t
#include <string.h>      // strcmp
#include <stdlib.h>      // atoi
#include <stdio.h>       // printf
#include "gizmo/gizmo.h" // gizmo descriptions

// gizmo description string
#ifndef GIZMO_DESCRIPTION
#define GIZMO_DESCRIPTION "none"
#endif

// type of command line argument
typedef enum {
	ARG_PRESENT,
	ARG_NUMBER,
	ARG_STRING
} argumentType;

// struct for command line argument 
typedef struct {
	// argument string
	const char* name;

	// argument description, for help
	const char* description;

	// argument type
	argumentType type;

	// is the argument present?
	int present;
	
	// argument value
	union {
		float number;
		const char* string;
	} value;
} argument;

// global arguments
argument globalArguments[] = {
    {
        .name = "help",
		.description = "Prints this listing, then quits",
        .type = ARG_PRESENT
    },
	{
		.name = "version",
		.description = "Prints current version, then quits",
		.type = ARG_PRESENT
	},
    {
        .name = "gl-version",
		.description = "Prints OpenGL renderer and version, then quits",
        .type = ARG_PRESENT
    },
	{
		.name = "editor",
		.description = "Starts render2 in editor mode, otherwise game mode is used",
		.type = ARG_PRESENT
	},
	{
		.name = "static",
		.description = "Starts render2 in static mode, physics step is frozen",
		.type = ARG_PRESENT
	},
	{
		.name = "scene",
		.description = "Specifies scene to load, otherwise default scene is used",
		.type = ARG_STRING
	},
	{
		.name = "gizmo",
		.description = "Specifies gizmo overlay configuration, comma separated. Allowed gizmos are: " GIZMO_DESCRIPTION,
		.type = ARG_STRING
	}
};

// number of arguments
#define NUM_GLOBAL_ARGS (sizeof(globalArguments) / sizeof(argument))

// consumes leading '--' of argument
static int consumeDashes(char** arg) {
	for(int i = 0; i < 2; i++) {
		if(!*arg) return 0;
		if(**arg != '-') return 0;

		(*arg)++;
	}

	return 1;
}

void globalArgGet(int argc, char* argv[]) {
	// go through given arguments
	for(int i = 1; i < argc; i++) {
		char* arg = argv[i];
		size_t cur = 0;

		if(!consumeDashes(&arg)) continue;
		while(arg[cur] && arg[cur] != '=') cur++;

        char* value = NULL;
        if(arg[cur] == '=') {
			arg[cur] = '\0';
			value = arg + cur + 1;
        }
		
		// match to actual commmand line arguments
		for(size_t j = 0; j < NUM_GLOBAL_ARGS; j++) {
			argument* globArg = &globalArguments[j];
			if(strcmp(globArg->name, arg) != 0) continue;

			// mark present
			globArg->present = 1;

			// get value
			switch(globArg->type) {
				case ARG_PRESENT:
					break;

				case ARG_NUMBER: {
					if(value) globArg->value.number = atof(value);
				} break;

				case ARG_STRING: {
					if(value) globArg->value.string = value;
				} break;

				default:
					break;
			}

			break;
		}
	}
}

int globalArgPresent(const char* arg) {
	// go through commmand line arguments
	for(size_t j = 0; j < NUM_GLOBAL_ARGS; j++) {
		argument* globArg = &globalArguments[j];
		if(strcmp(globArg->name, arg) != 0) continue;
	
		return globArg->present;
	}
	
	return 0;
}

float globalArgNumber(const char* arg) {
	// go through commmand line arguments
	for(size_t j = 0; j < NUM_GLOBAL_ARGS; j++) {
		argument* globArg = &globalArguments[j];
		if(strcmp(globArg->name, arg) != 0) continue;
	
		return globArg->value.number;
	}
	
	return 0;
}

const char* globalArgString(const char* arg) {
	// go through commmand line arguments
	for(size_t j = 0; j < NUM_GLOBAL_ARGS; j++) {
		argument* globArg = &globalArguments[j];
		if(strcmp(globArg->name, arg) != 0) continue;
	
		return globArg->value.string;
	}
	
	return 0;
}

void globalArgPrint() {
	printf("Available arguments:\n");

	// go through commmand line arguments
	for(size_t j = 0; j < NUM_GLOBAL_ARGS; j++) {
		argument* globArg = &globalArguments[j];
		
		printf("--%s:\t%s\n", globArg->name, globArg->description);
	}
}
