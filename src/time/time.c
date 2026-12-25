#include "time/time.h"  // absTime, deltaTime
#include <GLFW/glfw3.h> // GLFW window, input & timer API

float absTime() {
    return glfwGetTime();
}

// stored last time
double lastTime = 0;

float deltaTime() {
    double time = glfwGetTime();
    double delta = time - lastTime;
    lastTime = time;

    return delta;
}
