#ifndef ARGUMENT_H
#define ARGUMENT_H

// gets global command line arguments
void globalArgGet(int argc, char* argv[]);

// gets if command line argument is present
int globalArgPresent(const char* arg);

// gets number command line argument
float globalArgNumber(const char* arg);

// gets string command line argument
const char* globalArgString(const char* arg);

// prints all possible command line arguments
void globalArgPrint();

#endif
