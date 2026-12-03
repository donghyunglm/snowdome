#pragma once
#include <GL/glew.h>
#include <GL/glm/glm.hpp>
#include <vector>

struct Vertex { glm::vec3 position; glm::vec3 normal; glm::vec2 uv; };
static_assert(sizeof(Vertex) == sizeof(float) * 8, "Vertex must be 8 floats");

class Mesh {
public:
    Mesh() = default;
    ~Mesh();
    Mesh(const Mesh&) = delete;
    Mesh& operator=(const Mesh&) = delete;
    Mesh(Mesh&& other) noexcept;
    Mesh& operator=(Mesh&& other) noexcept;
    void upload(const std::vector<Vertex>& vertices);
    void draw() const;
private:
    GLuint vao_ = 0, vbo_ = 0;
    GLsizei count_ = 0;
};

