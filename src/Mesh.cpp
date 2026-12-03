#include "Mesh.h"
#include <utility>
#include <cstddef>
Mesh::~Mesh(){ if(vbo_) glDeleteBuffers(1,&vbo_); if(vao_) glDeleteVertexArrays(1,&vao_); }
Mesh::Mesh(Mesh&& o) noexcept : vao_(std::exchange(o.vao_,0)),vbo_(std::exchange(o.vbo_,0)),count_(std::exchange(o.count_,0)) {}
Mesh& Mesh::operator=(Mesh&& o) noexcept { if(this!=&o){ this->~Mesh(); vao_=std::exchange(o.vao_,0); vbo_=std::exchange(o.vbo_,0); count_=std::exchange(o.count_,0);} return *this; }
void Mesh::upload(const std::vector<Vertex>& v){ count_=static_cast<GLsizei>(v.size()); glGenVertexArrays(1,&vao_); glGenBuffers(1,&vbo_); glBindVertexArray(vao_); glBindBuffer(GL_ARRAY_BUFFER,vbo_); glBufferData(GL_ARRAY_BUFFER,v.size()*sizeof(Vertex),v.data(),GL_STATIC_DRAW); glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,sizeof(Vertex),(void*)offsetof(Vertex,position)); glEnableVertexAttribArray(0); glVertexAttribPointer(1,3,GL_FLOAT,GL_FALSE,sizeof(Vertex),(void*)offsetof(Vertex,normal)); glEnableVertexAttribArray(1); glVertexAttribPointer(2,2,GL_FLOAT,GL_FALSE,sizeof(Vertex),(void*)offsetof(Vertex,uv)); glEnableVertexAttribArray(2); glBindVertexArray(0); }
void Mesh::draw() const { glBindVertexArray(vao_); glDrawArrays(GL_TRIANGLES,0,count_); }



