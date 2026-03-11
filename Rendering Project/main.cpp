
#include <glad/gl.h> 
#define GLFW_INCLUDE_NONE    // Evita che GLFW includa automaticamente gl.h
#include <GLFW/glfw3.h>

#include <iostream> 

#include "WindowContext.h"
#include "Shader.h"
#include "PathConfig.h"


#include "hackathlonScene.h"

int main(int argc, char** argv) {
    if (argc < 2) {
        std::cout << "Usage: app.exe <path_to_json>\n";
        return -1;
    }

    // 1. Load Data
    hackathlonScene scene;
    scene.loadScene(argv[1]);

    CSGTreeBuilder treeCSG;
    treeCSG.build(scene.getRoot());
    treeCSG.printDebugInfo();
    // 2. Create Window
    
    const int SIZE{ 1000 };
    const char* WindowName{ "CSG Renderer" };
    SmallWindowContext context{ SIZE, SIZE, WindowName };

    // 3. GPU SETUP
    // ---------------------------------------------------------
    GLuint PrimBuffer;
    glGenBuffers(1, &PrimBuffer);
    glBindBuffer(GL_SHADER_STORAGE_BUFFER, PrimBuffer);
    glBufferData(GL_SHADER_STORAGE_BUFFER, treeCSG.primitives.size() * sizeof(GPUPrimitive), treeCSG.primitives.data(), GL_STATIC_DRAW);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 0, PrimBuffer); // Binding Point 0
    glBindBuffer(GL_SHADER_STORAGE_BUFFER, 0); // Unbind

    GLuint treeBuffer;
    glGenBuffers(1, &treeBuffer);
    glBindBuffer(GL_SHADER_STORAGE_BUFFER, treeBuffer);
    glBufferData(GL_SHADER_STORAGE_BUFFER, treeCSG.tree.size() * sizeof(GPUOperation), treeCSG.tree.data(), GL_STATIC_DRAW);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 1, treeBuffer); // Binding Point 1
    glBindBuffer(GL_SHADER_STORAGE_BUFFER, 0); // Unbind

    Shader shader(getShaderFullPath("SDF.vert").c_str(), getShaderFullPath("SDF.frag").c_str() );
    Shader fxaaShader(getShaderFullPath("fxaa.vert").c_str(), getShaderFullPath("fxaa.frag").c_str());

    // Need a dummy VAO for Core Profile to draw anything (even a full screen quad)
    GLuint VAO;
    glGenVertexArrays(1, &VAO);

    // --- FRAMEBUFFER FOR FXAA ---
    GLuint fxaaFBO;
    glGenFramebuffers(1, &fxaaFBO);
    glBindFramebuffer(GL_FRAMEBUFFER, fxaaFBO);

    GLuint fxaaTexture;
    glGenTextures(1, &fxaaTexture);
    glBindTexture(GL_TEXTURE_2D, fxaaTexture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, SIZE, SIZE, 0, GL_RGB, GL_UNSIGNED_BYTE, NULL);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, fxaaTexture, 0);

    GLuint fxaaRBO;
    glGenRenderbuffers(1, &fxaaRBO);
    glBindRenderbuffer(GL_RENDERBUFFER, fxaaRBO);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, SIZE, SIZE);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, fxaaRBO);

    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
        std::cout << "ERROR::FRAMEBUFFER:: FXAA Framebuffer is not complete!\n";
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    // ---------------------------------------------------------
    int i = 0;
    Camera camera (glm::vec3(0,0,40));

    std::cout << (int)treeCSG.tree.size() << "/n";
    
    int lastWidth = SIZE;
    int lastHeight = SIZE;
    
    // 4. Render Loop
    while (!context.shouldClose())
    {
        context.processInput(camera);
        context.updateTitle();

        int currentWidth = context.getWidth();
        int currentHeight = context.getHeight();

        // Handle window resize for FBO
        if (currentWidth != lastWidth || currentHeight != lastHeight) {
            glBindTexture(GL_TEXTURE_2D, fxaaTexture);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, currentWidth, currentHeight, 0, GL_RGB, GL_UNSIGNED_BYTE, NULL);
            glBindRenderbuffer(GL_RENDERBUFFER, fxaaRBO);
            glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, currentWidth, currentHeight); 
            lastWidth = currentWidth;
            lastHeight = currentHeight;
        }

        // 1. Render SDF scene to FXAA Framebuffer
        glBindFramebuffer(GL_FRAMEBUFFER, fxaaFBO);
        glViewport(0, 0, currentWidth, currentHeight);

        glClearColor(0.2f, 0.3f, 0.3f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

        // Note: You need to UseProgram() here
        shader.use(); 
        glm::vec2 u_resolution;
        float u_time = 0.f;

        glBindVertexArray(VAO);

        // Bind the SSBO before drawing 
        shader.bindBufferBase(GL_SHADER_STORAGE_BUFFER, 0, PrimBuffer);
        shader.bindBufferBase(GL_SHADER_STORAGE_BUFFER, 1, treeBuffer);
        shader.setFloat("u_time", (float)glfwGetTime());
        shader.setInt("u_nodeCount", treeCSG.primitives.size());
        shader.setInt("u_rootIndex", (int)treeCSG.tree.size() - 1 );

        shader.setVec2("u_resolution", glm::vec2(currentWidth, currentHeight));
        shader.setVec3("u_cameraPos", camera.Position);
        shader.setVec3("u_cameraDir",camera.Front);
        shader.setVec3("u_cameraUp",camera.Up);
        shader.setVec3("u_cameraRight",camera.Right);

        // Draw Quad for SDF
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);

        // 2. Render FXAA applied image to default Framebuffer
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glViewport(0, 0, currentWidth, currentHeight);
        glClearColor(1.0f, 1.0f, 1.0f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);

        fxaaShader.use();
        fxaaShader.setInt("screenTexture", 0);
        fxaaShader.setVec2("rcpFrame", glm::vec2(1.0f / currentWidth, 1.0f / currentHeight));

        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, fxaaTexture);

        // Draw Quad for FXAA
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);

        context.swapBuffersAndPollEvents();
        i++;
    }

    // Cleanup
    glDeleteFramebuffers(1, &fxaaFBO);
    glDeleteTextures(1, &fxaaTexture);
    glDeleteRenderbuffers(1, &fxaaRBO);
    glDeleteBuffers(1, &PrimBuffer);
    glDeleteBuffers(1, &treeBuffer);
    glDeleteVertexArrays(1, &VAO);

    return 0;
}
