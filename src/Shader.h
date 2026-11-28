#ifndef SHADER_H
#define SHADER_H

#include <glad/glad.h>
#include <glm/glm.hpp>

#include <fstream>
#include <iostream>
#include <sstream>
#include <string>

// 着色器加载器。
// 除了常规的 .vert / .frag 读取,额外支持 `#include "common/noise.glsl"` 这种写法,
// 让噪声、材质函数可以拆成独立文件复用,而主着色器仍是标准的独立 .vert/.frag。
class Shader
{
public:
    unsigned int ID = 0;
    // 编译/链接失败时置 false,调用方应直接报错退出,而不是继续渲染出一片黑
    bool valid = true;

    Shader(const char* vertexPath, const char* fragmentPath)
    {
        const std::string vertexCode = LoadWithIncludes(vertexPath);
        const std::string fragmentCode = LoadWithIncludes(fragmentPath);
        const char* vShaderCode = vertexCode.c_str();
        const char* fShaderCode = fragmentCode.c_str();

        unsigned int vertex, fragment;
        vertex = glCreateShader(GL_VERTEX_SHADER);
        glShaderSource(vertex, 1, &vShaderCode, NULL);
        glCompileShader(vertex);
        checkCompileErrors(vertex, "VERTEX");

        fragment = glCreateShader(GL_FRAGMENT_SHADER);
        glShaderSource(fragment, 1, &fShaderCode, NULL);
        glCompileShader(fragment);
        checkCompileErrors(fragment, "FRAGMENT");

        ID = glCreateProgram();
        glAttachShader(ID, vertex);
        glAttachShader(ID, fragment);
        glLinkProgram(ID);
        checkCompileErrors(ID, "PROGRAM");

        glDeleteShader(vertex);
        glDeleteShader(fragment);
    }

    void use() const { glUseProgram(ID); }

    void setBool(const std::string& name, bool value) const
    { glUniform1i(glGetUniformLocation(ID, name.c_str()), (int)value); }
    void setInt(const std::string& name, int value) const
    { glUniform1i(glGetUniformLocation(ID, name.c_str()), value); }
    void setFloat(const std::string& name, float value) const
    { glUniform1f(glGetUniformLocation(ID, name.c_str()), value); }
    void setVec2(const std::string& name, const glm::vec2& value) const
    { glUniform2fv(glGetUniformLocation(ID, name.c_str()), 1, &value[0]); }
    void setVec3(const std::string& name, const glm::vec3& value) const
    { glUniform3fv(glGetUniformLocation(ID, name.c_str()), 1, &value[0]); }
    void setVec3(const std::string& name, float x, float y, float z) const
    { glUniform3f(glGetUniformLocation(ID, name.c_str()), x, y, z); }
    void setVec4(const std::string& name, const glm::vec4& value) const
    { glUniform4fv(glGetUniformLocation(ID, name.c_str()), 1, &value[0]); }
    void setMat2(const std::string& name, const glm::mat2& mat) const
    { glUniformMatrix2fv(glGetUniformLocation(ID, name.c_str()), 1, GL_FALSE, &mat[0][0]); }
    void setMat3(const std::string& name, const glm::mat3& mat) const
    { glUniformMatrix3fv(glGetUniformLocation(ID, name.c_str()), 1, GL_FALSE, &mat[0][0]); }
    void setMat4(const std::string& name, const glm::mat4& mat) const
    { glUniformMatrix4fv(glGetUniformLocation(ID, name.c_str()), 1, GL_FALSE, &mat[0][0]); }

private:
    // -------- 读取文件,并把 #include "..." 递归内联 --------
    static std::string ReadFile(const std::string& path)
    {
        std::ifstream file(path);
        if (!file)
        {
            std::cout << "ERROR::SHADER::FILE_NOT_FOUND: " << path << std::endl;
            return {};
        }
        std::stringstream ss;
        ss << file.rdbuf();
        return ss.str();
    }

    static std::string DirectoryOf(const std::string& path)
    {
        const size_t pos = path.find_last_of("/\\");
        return (pos == std::string::npos) ? std::string(".") : path.substr(0, pos);
    }

    static std::string LoadWithIncludes(const std::string& path, int depth = 0)
    {
        if (depth > 8)
        {
            std::cout << "ERROR::SHADER::INCLUDE_TOO_DEEP: " << path << std::endl;
            return {};
        }

        const std::string source = ReadFile(path);
        if (source.empty())
            return source;

        const std::string dir = DirectoryOf(path);
        std::istringstream stream(source);
        std::ostringstream out;
        std::string line;

        while (std::getline(stream, line))
        {
            const size_t hash = line.find("#include");
            if (hash != std::string::npos && line.find('"') != std::string::npos)
            {
                const size_t first = line.find('"');
                const size_t last = line.find('"', first + 1);
                if (last != std::string::npos)
                {
                    const std::string includeName = line.substr(first + 1, last - first - 1);
                    const std::string includePath = dir + "/" + includeName;
                    out << LoadWithIncludes(includePath, depth + 1) << '\n';
                    continue;
                }
            }
            out << line << '\n';
        }
        return out.str();
    }

    void checkCompileErrors(GLuint shader, std::string type)
    {
        GLint success;
        GLchar infoLog[1024];
        if (type != "PROGRAM")
        {
            glGetShaderiv(shader, GL_COMPILE_STATUS, &success);
            if (!success)
            {
                valid = false;
                glGetShaderInfoLog(shader, 1024, NULL, infoLog);
                std::cout << "ERROR::SHADER_COMPILATION_ERROR of type: " << type << "\n"
                          << infoLog << "\n -- --------------------------------------------------- -- " << std::endl;
            }
        }
        else
        {
            glGetProgramiv(shader, GL_LINK_STATUS, &success);
            if (!success)
            {
                valid = false;
                glGetProgramInfoLog(shader, 1024, NULL, infoLog);
                std::cout << "ERROR::PROGRAM_LINKING_ERROR of type: " << type << "\n"
                          << infoLog << "\n -- --------------------------------------------------- -- " << std::endl;
            }
        }
    }
};
#endif
