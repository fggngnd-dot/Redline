#include "Shader.h"
#include "redline/Log.h"

#include <glm/glm.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <stdexcept>
#include <vector>

namespace redline {

namespace {
GLuint compile(GLenum type, const char* source, const std::string& name)
{
    GLuint shader = glCreateShader(type);
    glShaderSource(shader, 1, &source, nullptr);
    glCompileShader(shader);
    GLint ok = 0;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        GLint len = 0;
        glGetShaderiv(shader, GL_INFO_LOG_LENGTH, &len);
        std::vector<char> text(size_t(len) + 1);
        glGetShaderInfoLog(shader, len, nullptr, text.data());
        glDeleteShader(shader);
        throw std::runtime_error("Shader '" + name + "' (" + (type == GL_VERTEX_SHADER ? "vertex" : "fragment") +
                                 ") failed to compile:\n" + text.data());
    }
    return shader;
}
} // namespace

Shader::Shader(const char* vertexSource, const char* fragmentSource, const std::string& debugName)
{
    GLuint vs = compile(GL_VERTEX_SHADER, vertexSource, debugName);
    GLuint fs = compile(GL_FRAGMENT_SHADER, fragmentSource, debugName);
    m_program = glCreateProgram();
    glAttachShader(m_program, vs);
    glAttachShader(m_program, fs);
    glLinkProgram(m_program);
    glDeleteShader(vs);
    glDeleteShader(fs);

    GLint ok = 0;
    glGetProgramiv(m_program, GL_LINK_STATUS, &ok);
    if (!ok) {
        GLint len = 0;
        glGetProgramiv(m_program, GL_INFO_LOG_LENGTH, &len);
        std::vector<char> text(size_t(len) + 1);
        glGetProgramInfoLog(m_program, len, nullptr, text.data());
        glDeleteProgram(m_program);
        throw std::runtime_error("Shader '" + debugName + "' failed to link:\n" + text.data());
    }
}

Shader::~Shader() { glDeleteProgram(m_program); }
void Shader::bind() const { glUseProgram(m_program); }
void Shader::set(const char* name, int v) const { glUniform1i(glGetUniformLocation(m_program, name), v); }
void Shader::set(const char* name, float v) const { glUniform1f(glGetUniformLocation(m_program, name), v); }
void Shader::set(const char* name, const glm::vec2& v) const
{
    glUniform2fv(glGetUniformLocation(m_program, name), 1, glm::value_ptr(v));
}
void Shader::set(const char* name, const glm::vec3& v) const
{
    glUniform3fv(glGetUniformLocation(m_program, name), 1, glm::value_ptr(v));
}
void Shader::set(const char* name, const glm::vec4& v) const
{
    glUniform4fv(glGetUniformLocation(m_program, name), 1, glm::value_ptr(v));
}
void Shader::set(const char* name, const glm::mat4& v) const
{
    glUniformMatrix4fv(glGetUniformLocation(m_program, name), 1, GL_FALSE, glm::value_ptr(v));
}

GLint Shader::location(const char* name) const { return glGetUniformLocation(m_program, name); }
void Shader::set(GLint location, const glm::vec3& v) { glUniform3fv(location, 1, glm::value_ptr(v)); }
void Shader::set(GLint location, const glm::mat3& v) { glUniformMatrix3fv(location, 1, GL_FALSE, glm::value_ptr(v)); }

} // namespace redline
