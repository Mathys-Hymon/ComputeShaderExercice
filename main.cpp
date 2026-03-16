#include <fstream>
#include <sstream>
#include <string>

#include <glad/glad.h>
#include <GLFW/glfw3.h>
#include <vector>
#include <iostream>
#include <random>

#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"

#include "cmake-build-debug/_deps/glm-src/glm/fwd.hpp"
#include "cmake-build-debug/_deps/glm-src/glm/ext/matrix_clip_space.hpp"
#include "cmake-build-debug/_deps/glm-src/glm/matrix.hpp"

const int WINDOW_WIDTH = 1280;
const int WINDOW_HEIGHT = 720;
const float COLLISION_SIZE = 3.0f;

struct Particle
{
    float x, y, vx, vy;
    float r, g, b, padding1;
    float origX, origY, padding2, padding3;
};

float mouseX = 0, mouseY = 0;

void mouseCallback(GLFWwindow* window, const double xpos, const double ypos)
{
    mouseX = static_cast<float>(xpos);
    mouseY = WINDOW_HEIGHT - static_cast<float>(ypos);
}

std::string loadShaderSource(const std::string& filePath)
{
    std::ifstream file(filePath);

    if (!file.is_open())
        {
        std::cerr << "ERROR : Cant open shader : " << filePath << std::endl;
        return "";
    }

    std::stringstream buffer;
    buffer << file.rdbuf();
    return buffer.str();
}

GLuint compileShader(GLenum type, const std::string& sourceStr)
{
    const GLuint shader = glCreateShader(type);
    const char* source = sourceStr.c_str();

    glShaderSource(shader, 1, &source, nullptr);
    glCompileShader(shader);

    int success;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &success);

    if (!success)
        {
        char infoLog[512];
        glGetShaderInfoLog(shader, 512, NULL, infoLog);
        std::cerr << "ERROR Shader :\n" << infoLog << std::endl;
    }

    return shader;
}

GLuint createProgram(const std::string& computeShaderSourceStr)
{
    const GLuint shader = compileShader(GL_COMPUTE_SHADER, computeShaderSourceStr);
    const GLuint program = glCreateProgram();

    glAttachShader(program, shader);
    glLinkProgram(program);
    glDeleteShader(shader);

    return program;
}

std::vector<Particle> loadParticlesFromImage(const char* imagePath, int& width, int& height, float& outScale)
{
    std::vector<Particle> particles;
    int channels;

    stbi_set_flip_vertically_on_load(true);
    unsigned char* imgData = stbi_load(imagePath, &width, &height, &channels, 3);

    if (!imgData) { std::cerr << "ERROR Cant load image" << std::endl; return particles; }

    outScale = std::min(static_cast<float>(WINDOW_WIDTH) / static_cast<float>(width),
                        static_cast<float>(WINDOW_HEIGHT) / static_cast<float>(height)) * 0.9f;

    for (int y = 0; y < height; y++)
        {
        for (int x = 0; x < width; x++)
            {
                const unsigned char* pixel = imgData + (y * width + x) * 3;

                Particle p{};

                p.x = static_cast<float>(x) * outScale + (WINDOW_WIDTH - static_cast<float>(width) * outScale) / 2.0f;
                p.y = static_cast<float>(y) * outScale + (WINDOW_HEIGHT - static_cast<float>(height) * outScale) / 2.0f;

                p.origX = p.x;
                p.origY = p.y;

                p.vx = 0.0f; p.vy = 0.0f;
                p.r = static_cast<float>(pixel[0]) / 255.0f; p.g = static_cast<float>(pixel[1]) / 255.0f; p.b = static_cast<float>(pixel[2]) / 255.0f;

                p.padding1 = 0.0f; p.padding2 = 0.0f; p.padding3 = 0.0f;
                particles.push_back(p);
        }
    }

    stbi_image_free(imgData);

    return particles;
}

int main()
{
    glfwInit();
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);

    GLFWwindow* window = glfwCreateWindow(WINDOW_WIDTH, WINDOW_HEIGHT, "Compute Shader - LMB : Explosion | Hold RMB : Rewind", NULL, NULL);
    glfwMakeContextCurrent(window);
    glfwSetCursorPosCallback(window, mouseCallback);
    gladLoadGLLoader(reinterpret_cast<GLADloadproc>(glfwGetProcAddress));

    const std::string pass1Src = loadShaderSource("Shader/pass1.comp");
    const std::string pass2Src = loadShaderSource("Shader/pass2.comp");
    const std::string vertSrc  = loadShaderSource("Shader/render.vert");
    const std::string fragSrc  = loadShaderSource("Shader/render.frag");

    const GLuint pass1Program = createProgram(pass1Src);
    const GLuint pass2Program = createProgram(pass2Src);

    const GLuint vertexShader = compileShader(GL_VERTEX_SHADER, vertSrc);
    const GLuint fragmentShader = compileShader(GL_FRAGMENT_SHADER, fragSrc);
    const GLuint renderProgram = glCreateProgram();

    glAttachShader(renderProgram, vertexShader);
    glAttachShader(renderProgram, fragmentShader);
    glLinkProgram(renderProgram);

    int imgW, imgH; float scale;

    const std::vector<Particle> particles = loadParticlesFromImage("testImage.jpg", imgW, imgH, scale);
    if (particles.empty()) return -1;

    int gridWidth = std::ceil(static_cast<float>(WINDOW_WIDTH) / COLLISION_SIZE);
    int gridHeight = std::ceil(static_cast<float>(WINDOW_HEIGHT) / COLLISION_SIZE);

    GLuint particleSSBO;
    glGenBuffers(1, &particleSSBO);
    glBindBuffer(GL_SHADER_STORAGE_BUFFER, particleSSBO);
    glBufferData(GL_SHADER_STORAGE_BUFFER, particles.size() * sizeof(Particle), particles.data(), GL_DYNAMIC_DRAW);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 0, particleSSBO);

    GLuint gridSSBO;
    glGenBuffers(1, &gridSSBO);
    glBindBuffer(GL_SHADER_STORAGE_BUFFER, gridSSBO);
    glBufferData(GL_SHADER_STORAGE_BUFFER, gridWidth * gridHeight * sizeof(int), NULL, GL_DYNAMIC_DRAW);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 1, gridSSBO);

    GLuint emptyVAO;
    glGenVertexArrays(1, &emptyVAO);
    glPointSize(std::max(COLLISION_SIZE, scale));

    glUseProgram(renderProgram);

    glm::mat4 proj = glm::ortho(0.0f, static_cast<float>(WINDOW_WIDTH),
                             0.0f, static_cast<float>(WINDOW_HEIGHT), -1.0f, 1.0f);

    glUniformMatrix4fv(glGetUniformLocation(renderProgram, "projection"), 1, GL_FALSE, &proj[0][0]);

    float lastTime = glfwGetTime();

    while (!glfwWindowShouldClose(window))
    {
        const float currentTime = glfwGetTime();
        float deltaTime = currentTime - lastTime;
        if (deltaTime > 0.03f) deltaTime = 0.03f;
        lastTime = currentTime;

        const int workGroups = (particles.size() + 1023) / 1024;
        int clearValue = -1;

        glClearBufferData(GL_SHADER_STORAGE_BUFFER, GL_R32I, GL_RED_INTEGER, GL_INT, &clearValue);
        glMemoryBarrier(GL_SHADER_STORAGE_BARRIER_BIT);

        glUseProgram(pass1Program);
        glUniform1i(glGetUniformLocation(pass1Program, "gridWidth"), gridWidth);
        glUniform1i(glGetUniformLocation(pass1Program, "gridHeight"), gridHeight);
        glUniform1f(glGetUniformLocation(pass1Program, "colSize"), COLLISION_SIZE);
        glDispatchCompute(workGroups, 1, 1);
        glMemoryBarrier(GL_SHADER_STORAGE_BARRIER_BIT);

        glUseProgram(pass2Program);

        const int isMouseDown = glfwGetMouseButton(window, GLFW_MOUSE_BUTTON_LEFT) == GLFW_PRESS ? 1 : 0;
        const int isRightDown = glfwGetMouseButton(window, GLFW_MOUSE_BUTTON_RIGHT) == GLFW_PRESS ? 1 : 0;

        glUniform1f(glGetUniformLocation(pass2Program, "deltaTime"), deltaTime);
        glUniform2f(glGetUniformLocation(pass2Program, "mousePos"), mouseX, mouseY);
        glUniform1i(glGetUniformLocation(pass2Program, "gridWidth"), gridWidth);
        glUniform1i(glGetUniformLocation(pass2Program, "gridHeight"), gridHeight);
        glUniform1f(glGetUniformLocation(pass2Program, "screenWidth"), static_cast<float>(WINDOW_WIDTH));
        glUniform1f(glGetUniformLocation(pass2Program, "colSize"), COLLISION_SIZE);
        glUniform1i(glGetUniformLocation(pass2Program, "isClicked"), isMouseDown);
        glUniform1i(glGetUniformLocation(pass2Program, "isRightClicked"), isRightDown);

        glDispatchCompute(workGroups, 1, 1);
        glMemoryBarrier(GL_VERTEX_ATTRIB_ARRAY_BARRIER_BIT);

        glClearColor(0.05f, 0.05f, 0.05f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);

        glUseProgram(renderProgram);
        glBindVertexArray(emptyVAO);
        glDrawArrays(GL_POINTS, 0, particles.size());

        glfwSwapBuffers(window);
        glfwPollEvents();
    }

    return 0;
}