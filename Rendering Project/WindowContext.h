#pragma once
#ifndef WINDOW_CONTEXT_H
#define WINDOW_CONTEXT_H

#include <glad/gl.h>      
#define GLFW_INCLUDE_NONE  
#include <GLFW/glfw3.h>
#include "Camera.h"

class Scene;  // avoid circular include #include "EntityComponentSysetm.h"


// this class has the of abstracting the handling of the 
class WindowContext
{
public:
    WindowContext(const int width, const int height, const char* title);
    ~WindowContext();

    // disable copy clone
    WindowContext(const WindowContext&) = delete;
    WindowContext& operator=(const WindowContext&) = delete;

    // Metodi per il ciclo principale
    bool shouldClose() const;
    void processInput();
    void swapBuffersAndPollEvents();
    void updateTitle();
    // Accesso ai dati
    Camera& getCamera();
    float getDeltaTime();
    float getTotalTime() const ;
    int getHeight() const ;
    int getWidth() const ;

    // Metodo per collegare la scena per le callback
    void linkScene(Scene* scene);

    void close();

private:
    // Metodi di gestione interna degli eventi
    void onResize(int width, int height);
    void onMouseMove(double xpos, double ypos);

    // Dispatcher statici per le callback di GLFW
    static void DispatchResizeCallback(GLFWwindow* window, int width, int height);
    static void DispatchMouseCallback(GLFWwindow* window, double xpos, double ypos);

private:
    GLFWwindow* m_window = nullptr;
    Scene* m_linkedScene = nullptr; // Puntatore alla scena per il resize
    Camera m_camera;

    // Stato
    int m_width;
    int m_height;
    double m_deltaTime = 0.0;
    double m_lastFrame = 0.0;
    bool m_firstMouse = true;
    double m_lastX;
    double m_lastY;
    int m_frameCount{ 0 };
    double m_fps{ 0.0 };
    double m_fps_lastFrame{ 0.0 };
    char m_title[64];
};

#include <iostream>
#include <string>
class SmallWindowContext {
private:
    GLFWwindow* window;
    int width;
    int height;
    std::string title;

    // Mouse state variables
    double lastX;
    double lastY;
    bool firstMouse;

    // Pointer to the active camera (so callbacks can access it)
    Camera* activeCamera;

    // Variables for FPS calculation and Delta Time
    double lastTime;      // For FPS counter (1 second interval)
    double lastFrameTime; // For Delta Time (Time between frames)
    int nbFrames;
    double deltaTime;

    // ------------------------------------------------------------
    // Static Callbacks
    // ------------------------------------------------------------

    static void framebuffer_size_callback(GLFWwindow* window, int width, int height) {
        glViewport(0, 0, width, height);
    }

    // Static wrapper that forwards the call to the member function
    static void mouse_callback(GLFWwindow* window, double xpos, double ypos) {
        SmallWindowContext* context = static_cast<SmallWindowContext*>(glfwGetWindowUserPointer(window));
        if (context) {
            context->processMouseMovement(xpos, ypos);
        }
    }

    // Static wrapper for scroll
    static void scroll_callback(GLFWwindow* window, double xoffset, double yoffset) {
        SmallWindowContext* context = static_cast<SmallWindowContext*>(glfwGetWindowUserPointer(window));
        if (context && context->activeCamera) {
            context->activeCamera->ProcessMouseScroll(static_cast<float>(yoffset));
        }
    }

    // ------------------------------------------------------------
    // Member Logic
    // ------------------------------------------------------------

    void processMouseMovement(double xpos, double ypos) {
        if (!activeCamera) return;

        if (firstMouse) {
            lastX = xpos;
            lastY = ypos;
            firstMouse = false;
        }

        float xoffset = static_cast<float>(xpos - lastX);
        float yoffset = static_cast<float>(lastY - ypos); // Reversed since Y-coordinates range from bottom to top

        lastX = xpos;
        lastY = ypos;

        activeCamera->ProcessMouseMovement(xoffset, yoffset);
    }

public:
    SmallWindowContext(int w, int h, const char* t)
        : width(w), height(h), title(t), window(nullptr),
        lastTime(0.0), lastFrameTime(0.0), nbFrames(0), deltaTime(0.0f),
        firstMouse(true), activeCamera(nullptr)
    {
        // Initialize middle of screen for mouse
        lastX = width / 2.0;
        lastY = height / 2.0;

        // 1. Initialize GLFW
        if (!glfwInit()) {
            std::cerr << "Failed to initialize GLFW" << std::endl;
            exit(-1);
        }

        // 2. Configure GLFW
        glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4);
        glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
        glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);

#ifdef __APPLE__
        glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GL_TRUE);
#endif

        // 3. Create Window
        window = glfwCreateWindow(width, height, title.c_str(), NULL, NULL);
        if (window == NULL) {
            std::cerr << "Failed to create GLFW window" << std::endl;
            glfwTerminate();
            exit(-1);
        }
        glfwMakeContextCurrent(window);

        // 4. Load GLAD
        if (!gladLoadGL(glfwGetProcAddress)) {
            std::cerr << "Failed to initialize GLAD" << std::endl;
            exit(-1);
        }

        // 5. Set Viewport and User Pointer
        glViewport(0, 0, width, height);

        // **IMPORTANT**: Store 'this' pointer in the window so static callbacks can access it
        glfwSetWindowUserPointer(window, this);

        // 6. Set Callbacks
        glfwSetFramebufferSizeCallback(window, framebuffer_size_callback);
        glfwSetCursorPosCallback(window, mouse_callback);
        glfwSetScrollCallback(window, scroll_callback);

        // 7. Input Mode: Capture the cursor (FPS style)
        glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_DISABLED);

        // Initialize timers
        lastTime = glfwGetTime();
        lastFrameTime = lastTime;
    }

    ~SmallWindowContext() {
        glfwTerminate();
    }

    bool shouldClose() const {
        return glfwWindowShouldClose(window);
    }

    // Update processInput to link the camera and calculate per-frame DeltaTime
    void processInput(Camera& camera) {
        // Link the camera so the mouse callback works
        activeCamera = &camera;

        // Calculate DeltaTime for this specific frame
        double currentFrame = glfwGetTime();
        deltaTime = currentFrame - lastFrameTime;
        lastFrameTime = currentFrame;

        // Keyboard inputs
        if (glfwGetKey(window, GLFW_KEY_ESCAPE) == GLFW_PRESS)
            glfwSetWindowShouldClose(window, true);

        if (glfwGetKey(window, GLFW_KEY_W) == GLFW_PRESS)                 camera.ProcessKeyboard(FORWARD, (float)deltaTime);
        if (glfwGetKey(window, GLFW_KEY_S) == GLFW_PRESS)                 camera.ProcessKeyboard(BACKWARD, (float)deltaTime);
        if (glfwGetKey(window, GLFW_KEY_A) == GLFW_PRESS)                 camera.ProcessKeyboard(LEFT, (float)deltaTime);
        if (glfwGetKey(window, GLFW_KEY_D) == GLFW_PRESS)                 camera.ProcessKeyboard(RIGHT, (float)deltaTime);
        if (glfwGetKey(window, GLFW_KEY_LEFT_CONTROL) == GLFW_PRESS)      camera.ProcessKeyboard(CTRL_P, (float)deltaTime);
        if (glfwGetKey(window, GLFW_KEY_LEFT_CONTROL) == GLFW_RELEASE)    camera.ProcessKeyboard(CTRL_R, (float)deltaTime);
    }

    void updateTitle() {
        // Only update the title text every 1 second
        double currentTime = glfwGetTime();
        nbFrames++;

        if (currentTime - lastTime >= 1.0) {
            std::string dynamicTitle = title + " - [" + std::to_string(1000.0 / double(nbFrames)) + " ms/frame] ["
                + std::to_string(nbFrames) + " FPS]";

            glfwSetWindowTitle(window, dynamicTitle.c_str());

            nbFrames = 0;
            lastTime += 1.0;
        }
    }

    void swapBuffersAndPollEvents() {
        glfwSwapBuffers(window);
        glfwPollEvents();
    }

    GLFWwindow* getWindow() const { return window; }
    int getWidth() const { return width; }
    int getHeight() const { return height; }
};
#endif