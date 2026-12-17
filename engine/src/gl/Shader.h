#pragma once
#include "GL.h"
#include <glm/fwd.hpp>
#include <string>

namespace redline {

// A compiled GPU program (vertex + fragment shader).
class Shader {
public:
    Shader(const char* vertexSource, const char* fragmentSource, const std::string& debugName);
    ~Shader();
    Shader(const Shader&) = delete;
    Shader& operator=(const Shader&) = delete;

    void bind() const;
    void set(const char* name, int value) const;
    void set(const char* name, float value) const;
    void set(const char* name, const glm::vec2& value) const;
    void set(const char* name, const glm::vec3& value) const;
    void set(const char* name, const glm::vec4& value) const;
    void set(const char* name, const glm::mat4& value) const;

    // For uniforms set many times a frame: look the slot up once, then set it.
    GLint location(const char* name) const;
    static void set(GLint location, const glm::vec3& value);
    static void set(GLint location, const glm::mat3& value);

private:
    GLuint m_program = 0;
};

} // namespace redline
