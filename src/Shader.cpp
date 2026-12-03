#include "Shader.h"
#include <fstream>
#include <sstream>
#include <iostream>
#include <stdexcept>
static std::string readText(const std::string& p){std::ifstream f(p); if(!f) throw std::runtime_error("Cannot open shader: "+p); std::stringstream s;s<<f.rdbuf();return s.str();}
static GLuint compile(GLenum type,const std::string& src){GLuint s=glCreateShader(type);const char* p=src.c_str();glShaderSource(s,1,&p,nullptr);glCompileShader(s);GLint ok=0;glGetShaderiv(s,GL_COMPILE_STATUS,&ok);if(!ok){GLint n=0;glGetShaderiv(s,GL_INFO_LOG_LENGTH,&n);std::string log(n,'\0');glGetShaderInfoLog(s,n,nullptr,log.data());std::cerr<<log<<std::endl;glDeleteShader(s);throw std::runtime_error("Shader compile failed");}return s;}
GLuint loadProgram(const std::string& vp,const std::string& fp){GLuint vs=compile(GL_VERTEX_SHADER,readText(vp)),fs=compile(GL_FRAGMENT_SHADER,readText(fp)),pr=glCreateProgram();glAttachShader(pr,vs);glAttachShader(pr,fs);glLinkProgram(pr);glDeleteShader(vs);glDeleteShader(fs);GLint ok=0;glGetProgramiv(pr,GL_LINK_STATUS,&ok);if(!ok)throw std::runtime_error("Shader link failed");return pr;}


