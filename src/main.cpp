#include <GL/glew.h>
#include <GL/glfw3.h>
#include <GL/glm/glm.hpp>
#include <GL/glm/gtc/matrix_transform.hpp>
#include <GL/glm/gtc/type_ptr.hpp>
#include "Common.h"
#include "harim/HarimModule.h"
#include "wonwoo/WonwooModule.h"
#include <iostream>
#include <vector>
#include <stdexcept>
#include <algorithm>
#include <cmath>

namespace {
struct Camera { float yaw=0.72f,pitch=0.28f,distance=16.0f; bool dragging=false; double x=0,y=0; } camera;
SceneState state;
glm::vec3 exteriorSnowmanPosition{0.0f};
GLuint program=0; Mesh box,sphere,cylinder,cone,hemisphere;
int width=1000,height=720;
void draw(const Mesh& m,glm::vec3 pos,glm::vec3 scale,glm::vec3 color){glm::mat4 model=glm::translate(glm::mat4(1),pos);model=glm::scale(model,scale);glUniformMatrix4fv(glGetUniformLocation(program,"uModel"),1,GL_FALSE,glm::value_ptr(model));glUniform3fv(glGetUniformLocation(program,"uColor"),1,glm::value_ptr(color));m.draw();}
void keyCallback(GLFWwindow* w,int key,int,int action,int){if(key==GLFW_KEY_ESCAPE&&action==GLFW_PRESS)glfwSetWindowShouldClose(w,1);if(action==GLFW_PRESS){switch(key){case GLFW_KEY_C:state.autoTour=!state.autoTour;break;case GLFW_KEY_1:state.night=false;break;case GLFW_KEY_2:state.night=true;break;case GLFW_KEY_L:state.houseLight=!state.houseLight;break;case GLFW_KEY_N:state.snowEnabled=!state.snowEnabled;break;case GLFW_KEY_T:state.domeVisible=!state.domeVisible;break;case GLFW_KEY_SPACE:break;case GLFW_KEY_V:if(!state.firstPerson){exteriorSnowmanPosition=state.snowmanPosition;state.firstPerson=true;}else{state.firstPerson=false;state.snowmanPosition=exteriorSnowmanPosition;}camera.dragging=false;glfwSetInputMode(w,GLFW_CURSOR,state.firstPerson?GLFW_CURSOR_DISABLED:GLFW_CURSOR_NORMAL);glfwGetCursorPos(w,&camera.x,&camera.y);break;case GLFW_KEY_R:Harim::reset(state);Wonwoo::reset(state);state=SceneState{};exteriorSnowmanPosition=glm::vec3(0.0f);camera.dragging=false;glfwSetInputMode(w,GLFW_CURSOR,GLFW_CURSOR_NORMAL);glfwGetCursorPos(w,&camera.x,&camera.y);break;default:break;}}Harim::onKey(state,key,action);Wonwoo::onKey(state,key,action);}
void mouseButton(GLFWwindow* w,int button,int action,int){if(!state.firstPerson && button==GLFW_MOUSE_BUTTON_LEFT){camera.dragging=action==GLFW_PRESS;glfwGetCursorPos(w,&camera.x,&camera.y);}}
void cursor(GLFWwindow*,double x,double y){if(state.firstPerson){state.firstPersonYaw+=float(x-camera.x)*.003f;state.firstPersonPitch=glm::clamp(state.firstPersonPitch-float(y-camera.y)*.003f,-1.35f,1.35f);}else if(camera.dragging){camera.yaw+=float(x-camera.x)*.008f;camera.pitch=glm::clamp(camera.pitch+float(y-camera.y)*.008f,-1.35f,1.35f);}camera.x=x;camera.y=y;}
void scroll(GLFWwindow*,double,double y){camera.distance=glm::clamp(camera.distance-float(y)*.7f,7.0f,30.0f);}
void framebuffer(GLFWwindow*,int w,int h){width=w;height=std::max(1,h);glViewport(0,0,w,height);}
void buildMeshes(){box.upload(Geometry::makeBox());sphere.upload(Geometry::makeUvSphere());cylinder.upload(Geometry::makeCylinder());cone.upload(Geometry::makeCone());hemisphere.upload(Geometry::makeHemisphere());}
void drawWinterTree(float x, float z, float scale) {
    draw(cylinder,{x,.40f*scale,z},{.18f*scale,.8f*scale,.18f*scale},{.30f,.19f,.12f});
    draw(cone,{x,1.0f*scale,z},{.85f*scale,1.5f*scale,.85f*scale},{.07f,.31f,.18f});
    draw(cone,{x,1.65f*scale,z},{.62f*scale,1.25f*scale,.62f*scale},{.09f,.39f,.23f});
    draw(cone,{x,2.12f*scale,z},{.40f*scale,.95f*scale,.40f*scale},{.91f,.96f,1.0f});
}
void drawWinterCabin(float x, float z) {
    draw(box,{x,.55f,z},{1.7f,1.1f,1.4f},{.59f,.34f,.22f});
    draw(cone,{x,1.39f,z},{1.28f,.8f,1.18f},{.81f,.89f,.95f});
    draw(box,{x,.22f,z+.72f},{.34f,.55f,.05f},{.20f,.12f,.08f});
    const glm::vec3 window=state.houseLight?glm::vec3(1.0f,.72f,.30f):glm::vec3(.40f,.58f,.70f);
    draw(box,{x-.51f,.70f,z+.73f},{.32f,.30f,.05f},window);
    draw(box,{x+.51f,.70f,z+.73f},{.32f,.30f,.05f},window);
}
void drawLantern(float x, float z) {
    draw(cylinder,{x,.43f,z},{.055f,.86f,.055f},{.22f,.23f,.27f});
    draw(box,{x,.96f,z},{.22f,.26f,.22f},state.houseLight?glm::vec3(1.0f,.72f,.30f):glm::vec3(.50f,.62f,.70f));
    draw(cone,{x,1.15f,z},{.18f,.15f,.18f},{.24f,.25f,.29f});
}
void drawInteriorVillage(){
    // A larger walkable snowfield surrounds the original central scene.
    draw(box,{0,-.235f,0},{24.0f,.18f,24.0f},{.84f,.91f,.98f});
    const glm::vec3 trees[]={{-4,0,-3.4f},{-6,0,-6},{-2,0,-8},{2,0,-8.5f},{5,0,-5.5f},{7.5f,0,-2.2f},{8,0,4},{5,0,8},{1.5f,0,8.8f},{-3,0,8.2f},{-7,0,5.6f},{-8,0,0}};
    for(size_t i=0;i<sizeof(trees)/sizeof(trees[0]);++i)drawWinterTree(trees[i].x,trees[i].z,(i%3==0)?1.15f:.85f);
    drawWinterCabin(-5.8f,-4.5f);drawWinterCabin(4.5f,5.8f);
    drawLantern(-3.3f,2.2f);drawLantern(3.2f,-3.4f);drawLantern(2.8f,5.4f);
    // A low fence and a small frozen pond give the village places to discover.
    for(int i=0;i<6;++i)draw(box,{-6.4f+i*.55f,.28f,3.0f},{.08f,.56f,.08f},{.42f,.28f,.17f});
    draw(box,{-5.05f,.40f,3.0f},{2.8f,.08f,.08f},{.42f,.28f,.17f});
    draw(box,{-5.05f,.20f,3.0f},{2.8f,.08f,.08f},{.42f,.28f,.17f});
    draw(cylinder,{6.2f,-.035f,1.8f},{1.35f,.03f,.85f},{.42f,.73f,.86f});
    draw(sphere,{-3.9f,.18f,5.5f},{.45f,.18f,.3f},{.76f,.83f,.88f});
}
void renderScene(const glm::mat4& view,const glm::mat4& proj,const glm::vec3& eye){glUseProgram(program);glUniformMatrix4fv(glGetUniformLocation(program,"uView"),1,GL_FALSE,glm::value_ptr(view));glUniformMatrix4fv(glGetUniformLocation(program,"uProjection"),1,GL_FALSE,glm::value_ptr(proj));glUniform3fv(glGetUniformLocation(program,"uCameraPosition"),1,glm::value_ptr(eye));glUniform3f(glGetUniformLocation(program,"uLightDirection"),-0.4f,-1.0f,-0.3f);glUniform1f(glGetUniformLocation(program,"uAmbient"),state.night?.12f:.35f);glUniform1f(glGetUniformLocation(program,"uAlpha"),1.0f);
 if(state.firstPerson)drawInteriorVillage();
 draw(box,{0,-.27f,0},{9.4f,.27f,9.4f},{.84f,.91f,1}); if(!state.firstPerson){draw(cylinder,{0,-.85f,0},{5.3f,.9f,5.3f},{.27f,.18f,.13f}); draw(cylinder,{0,-1.38f,0},{4.8f,.2f,4.8f},{.52f,.32f,.18f});}
 // House
 draw(box,{-.8f,.55f,0},{1.7f,1.1f,1.45f},{.68f,.32f,.2f}); draw(cone,{-.8f,1.45f,0},{1.35f,.85f,1.3f},{.28f,.16f,.14f}); draw(box,{-.8f,.25f,.74f},{.34f,.62f,.05f},{.22f,.12f,.08f}); draw(box,{-1.28f,.68f,.75f},{.3f,.3f,.04f},{.72f,.88f,1}); draw(box,{-0.3f,.68f,.75f},{.3f,.3f,.04f},{.72f,.88f,1});
 // Pine tree
 draw(cylinder,{1.55f,.48f,-.5f},{.22f,.95f,.22f},{.32f,.2f,.12f}); draw(cone,{1.55f,1.05f,-.5f},{1.15f,1.4f,1.15f},{.07f,.32f,.18f}); draw(cone,{1.55f,1.65f,-.5f},{.9f,1.25f,.9f},{.08f,.4f,.22f}); draw(cone,{1.55f,2.15f,-.5f},{.62f,1.05f,.62f},{.1f,.46f,.26f});
 // Hide the snowman body when the camera is at its eye level.
 if(!state.firstPerson){draw(sphere,state.snowmanPosition+glm::vec3(.35f,.12f,1.55f),{.204f,.165f,.174f},{.94f,.97f,1}); draw(sphere,state.snowmanPosition+glm::vec3(.35f,.273f,1.55f),{.144f,.126f,.129f},{.97f,.99f,1}); draw(sphere,state.snowmanPosition+glm::vec3(.35f,.384f,1.55f),{.096f,.096f,.096f},{.98f,.99f,1});}
 RenderContext ctx{program,&view,&proj,eye};Wonwoo::render(ctx,state);Harim::render(ctx,state);
 // translucent-looking dome shell, baseline alpha blend; depth writes off for shell
 if(state.domeVisible && !state.firstPerson){glEnable(GL_BLEND);glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);glDepthMask(GL_FALSE);glm::mat4 domeModel=glm::scale(glm::mat4(1.0f),glm::vec3(5.0f));glUniformMatrix4fv(glGetUniformLocation(program,"uModel"),1,GL_FALSE,glm::value_ptr(domeModel));glUniform3f(glGetUniformLocation(program,"uColor"),.55f,.82f,.95f);glUniform1f(glGetUniformLocation(program,"uAlpha"),state.domeAlpha);hemisphere.draw();glDepthMask(GL_TRUE);glDisable(GL_BLEND);}
}
}
int main(){if(!glfwInit()){std::cerr<<"GLFW init failed\n";return -1;}glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR,3);glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR,3);glfwWindowHint(GLFW_OPENGL_PROFILE,GLFW_OPENGL_CORE_PROFILE);GLFWwindow* w=glfwCreateWindow(width,height,"SnowDome Base",nullptr,nullptr);if(!w){glfwTerminate();return -1;}glfwMakeContextCurrent(w);glewExperimental=GL_TRUE;if(glewInit()!=GLEW_OK){glfwDestroyWindow(w);glfwTerminate();return -1;}glGetError();glfwSetKeyCallback(w,keyCallback);glfwSetMouseButtonCallback(w,mouseButton);glfwSetCursorPosCallback(w,cursor);glfwSetScrollCallback(w,scroll);glfwSetFramebufferSizeCallback(w,framebuffer);glEnable(GL_DEPTH_TEST);try{program=loadProgram("shaders/scene.vert","shaders/scene.frag");buildMeshes();Harim::initialize(state);Wonwoo::initialize(state);}catch(const std::exception& e){std::cerr<<e.what()<<"\n";glfwTerminate();return -1;}
 double last=glfwGetTime();while(!glfwWindowShouldClose(w)){double now=glfwGetTime();state.deltaTime=float(now-last);state.timeSeconds=float(now);last=now;Harim::update(state,state.deltaTime);Wonwoo::update(state,state.deltaTime);if(state.autoTour && !state.firstPerson)camera.yaw+=state.deltaTime*.25f;glm::vec3 eye{camera.distance*cos(camera.pitch)*sin(camera.yaw),camera.distance*sin(camera.pitch)+1,camera.distance*cos(camera.pitch)*cos(camera.yaw)};glm::vec3 target{0,.3f,0};if(state.firstPerson){eye=state.snowmanPosition+glm::vec3(.35f,.384f,1.55f);target=eye+glm::vec3(std::cos(state.firstPersonPitch)*std::cos(state.firstPersonYaw),std::sin(state.firstPersonPitch),std::cos(state.firstPersonPitch)*std::sin(state.firstPersonYaw));}glm::mat4 view=glm::lookAt(eye,target,{0,1,0}),proj=glm::perspective(glm::radians(45.0f),float(width)/height,.1f,100.0f);glClearColor(state.night?.025f:.42f,state.night?.04f:.62f,state.night?.1f:.82f,1);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);renderScene(view,proj,eye);glfwSwapBuffers(w);glfwPollEvents();}Harim::shutdown();glDeleteProgram(program);glfwDestroyWindow(w);glfwTerminate();return 0;}




