#include "Shader.h"
#include "redline/DiskCache.h"
#include "redline/Log.h"

#include <glm/glm.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <cstring>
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

namespace {

// Program binaries need the driver to offer at least one format.
bool programBinariesAvailable()
{
    static const bool available = [] {
        if (!glGetProgramBinary || !glProgramBinary || !glProgramParameteri)
            return false;
        GLint formats = 0;
        glGetIntegerv(GL_NUM_PROGRAM_BINARY_FORMATS, &formats);
        return formats > 0;
    }();
    return available;
}

// A program binary is only good for this exact driver and card.
cache::Key programKey(const char* vertexSource, const char* fragmentSource)
{
    auto text = [](GLenum what) {
        const GLubyte* s = glGetString(what);
        return std::string(s ? reinterpret_cast<const char*>(s) : "");
    };
    return cache::Hasher()
        .add(text(GL_VENDOR))
        .add(text(GL_RENDERER))
        .add(text(GL_VERSION))
        .add(vertexSource)
        .add(fragmentSource)
        .key();
}

} // namespace

Shader::Shader(const char* vertexSource, const char* fragmentSource, const std::string& debugName)
{
    // First, the program the driver built last time (skips compiling and
    // linking, and with them most of the driver's work at the first draw).
    const bool binaries = programBinariesAvailable() && cache::enabled();
    cache::Key key;
    if (binaries) {
        key = programKey(vertexSource, fragmentSource);
        std::vector<uint8_t> blob;
        if (cache::load("gl-programs", key, blob) && blob.size() > sizeof(GLenum)) {
            GLenum format = 0;
            std::memcpy(&format, blob.data(), sizeof format);
            m_program = glCreateProgram();
            glProgramBinary(m_program, format, blob.data() + sizeof format, GLsizei(blob.size() - sizeof format));
            GLint ok = 0;
            glGetProgramiv(m_program, GL_LINK_STATUS, &ok);
            if (ok)
                return;
            // A driver update can refuse an old binary: build it from source below.
            glDeleteProgram(m_program);
            m_program = 0;
        }
    }

    GLuint vs = compile(GL_VERTEX_SHADER, vertexSource, debugName);
    GLuint fs = compile(GL_FRAGMENT_SHADER, fragmentSource, debugName);
    m_program = glCreateProgram();
    if (binaries)
        glProgramParameteri(m_program, GL_PROGRAM_BINARY_RETRIEVABLE_HINT, GL_TRUE);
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
    if (binaries) {
        GLint length = 0;
        glGetProgramiv(m_program, GL_PROGRAM_BINARY_LENGTH, &length);
        if (length > 0) {
            std::vector<uint8_t> blob(sizeof(GLenum) + size_t(length));
            GLenum format = 0;
            GLsizei written = 0;
            glGetProgramBinary(m_program, length, &written, &format, blob.data() + sizeof format);
            if (written > 0) {
                std::memcpy(blob.data(), &format, sizeof format);
                cache::store("gl-programs", key, blob.data(), sizeof format + size_t(written));
            }
        }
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
