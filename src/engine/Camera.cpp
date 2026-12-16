//
//  Camera.cpp
//  libRealSpace
//
//  Created by Fabien Sanglard on 12/30/2013.
//  Copyright (c) 2013 Fabien Sanglard. All rights reserved.
//

#include "Camera.h"

void Camera::setPersective(float fovy, float aspect, float zNear, float zFar) {
    this->fovy = fovy;
    this->aspect = aspect;
    this->zNear = zNear;
    this->zFar = zFar;
    this->update();
}
void Camera::update() {
    float zoomedFovy = fovy / zoom;  // <-- application du zoom
    float f = (float)(1 / tan(zoomedFovy * DEG_TO_RAD / 2));
    mproj.v[0][0] = f / aspect;
    mproj.v[1][0] = 0;
    mproj.v[2][0] = 0;
    mproj.v[3][0] = 0;
    mproj.v[0][1] = 0;
    mproj.v[1][1] = f;
    mproj.v[2][1] = 0;
    mproj.v[3][1] = 0;
    mproj.v[0][2] = 0;
    mproj.v[1][2] = 0;
    mproj.v[2][2] = (zFar + zNear) / (zNear - zFar);
    mproj.v[3][2] = 2 * (zFar * zNear) / (zNear - zFar);
    mproj.v[0][3] = 0;
    mproj.v[1][3] = 0;
    mproj.v[2][3] = -1;
    mproj.v[3][3] = 0;
}

void Camera::setProjectionMatrix(const Matrix& projection) {
    this->mproj = projection;
}

void Camera::setViewMatrix(const Matrix& view) {
    this->mview = view;
}

void Camera::lookAt(Point3D *lookAt) {

    // Update orientation
    Vector3D vN(this->position);
    vN.Substract(lookAt);

    Vector3D up = {0, 1, 0};
    Vector3D vU = up.CrossProduct(&vN);

    vU.Normalize();
    vN.Normalize();

    // determine v by crossing n and u
    Vector3D vV = vN.CrossProduct(&vU);

    Matrix m;
    m.v[0][0] = vU.x;
    m.v[1][0] = vU.y;
    m.v[2][0] = vU.z;
    m.v[3][0] = 0;
    m.v[0][1] = vV.x;
    m.v[1][1] = vV.y;
    m.v[2][1] = vV.z;
    m.v[3][1] = 0;
    m.v[0][2] = vN.x;
    m.v[1][2] = vN.y;
    m.v[2][2] = vN.z;
    m.v[3][2] = 0;
    m.v[0][3] = 0.0f;
    m.v[1][3] = 0.0f;
    m.v[2][3] = 0.0f;
    m.v[3][3] = 1.0f;

    orientation.FromMatrix(&m);
    CalcViewMatrix();
}

void Camera::lookAt(Point3D *lookAt, Vector3D *up) {

    // Update orientation
    Vector3D vN(this->position);
    vN.Substract(lookAt);

    Vector3D vU = up->CrossProduct(&vN);

    vU.Normalize();
    vN.Normalize();

    // determine v by crossing n and u
    Vector3D vV = vN.CrossProduct(&vU);

    Matrix m;
    m.v[0][0] = vU.x;
    m.v[1][0] = vU.y;
    m.v[2][0] = vU.z;
    m.v[3][0] = 0;
    m.v[0][1] = vV.x;
    m.v[1][1] = vV.y;
    m.v[2][1] = vV.z;
    m.v[3][1] = 0;
    m.v[0][2] = vN.x;
    m.v[1][2] = vN.y;
    m.v[2][2] = vN.z;
    m.v[3][2] = 0;
    m.v[0][3] = 0.0f;
    m.v[1][3] = 0.0f;
    m.v[2][3] = 0.0f;
    m.v[3][3] = 1.0f;

    orientation.FromMatrix(&m);
    CalcViewMatrix();
}

void Camera::SetPosition(Point3D *position) {
    this->position = *position;
    CalcViewMatrix();
}

void Camera::setOrientation(Quaternion *orientation) {
    this->orientation = *orientation;
    CalcViewMatrix();
}

void Camera::rotate(float pitch, float yaw, float roll) {

    Matrix rollRot;
    rollRot.Identity();
    rollRot.rotateM(roll, 0, 0, 1);
    rollRot.rotateM(pitch, 1, 0, 0);
    rollRot.rotateM(yaw, 0, 1, 0);
    Matrix m = orientation.ToMatrix();
    m.Multiply(&rollRot);
    orientation.FromMatrix(&m);
    CalcViewMatrix();
}
void Camera::resetRotate() {

    Matrix rollRot;
    rollRot.Identity();
    orientation.FromMatrix(&rollRot);
    CalcViewMatrix();
}


void Camera::CalcViewMatrix(void) {

    this->mview = orientation.ToMatrix();
    // Set the translation part.
    Matrix translation;
    translation.Identity();
    translation.v[3][0] = -position.x;
    translation.v[3][1] = -position.y;
    translation.v[3][2] = -position.z;

    this->mview.Multiply(&translation);
}

Point3D Camera::getPosition(void) { return this->position; }

Quaternion Camera::getOrientation(void) { return this->orientation; }

Matrix *Camera::getProjectionMatrix(void) {
    return this->m_useCustomMatrices ? &this->mprojCustom : &this->mproj;
}

Matrix *Camera::getViewMatrix(void) {
    return this->m_useCustomMatrices ? &this->mviewCustom : &this->mview;
}

void Camera::setCustomMatrices(const Matrix& projection, const Matrix& view) {
    this->mprojCustom = projection;
    this->mviewCustom = view;
    this->m_useCustomMatrices = true;
}

void Camera::clearCustomMatrices() {
    this->m_useCustomMatrices = false;
}

bool Camera::inView(const Vector3D &point) {
    Vector3D d = {point.x - this->position.x, point.y - this->position.y, point.z - this->position.z};
    Vector3D f = this->getForward(), r = this->getRight(), u = this->getUp();
    float depth = d.x * f.x + d.y * f.y + d.z * f.z;
    if (depth <= 0.0f) {
        return false;
    }
    float half_v = tanf(this->fovy * 0.5f * (float) M_PI / 180.0f);
    float half_h = half_v * (this->aspect > 0.0f ? this->aspect : 1.0f);
    float x = d.x * r.x + d.y * r.y + d.z * r.z;
    float y = d.x * u.x + d.y * u.y + d.z * u.z;
    return fabsf(x) <= depth * half_h && fabsf(y) <= depth * half_v;
}

Vector3D Camera::getForward(void) { 
    Matrix m = orientation.ToMatrix();
    Vector3D forward;
    forward.x = -m.v[0][2];
    forward.y = -m.v[1][2];
    forward.z = -m.v[2][2];
    return forward;
}

Vector3D Camera::getUp(void) { 
    Matrix m = orientation.ToMatrix();
    Vector3D up;
    up.x = m.v[0][1];
    up.y = m.v[1][1];
    up.z = m.v[2][1];
    return up;
}

Vector3D Camera::getRight(void) { 
    Matrix m = orientation.ToMatrix();
    Vector3D right;
    right.x = m.v[0][0];
    right.y = m.v[1][0];
    right.z = m.v[2][0];
    return right;
}

void Camera::moveForward(void) {
    Matrix m = orientation.ToMatrix();
    this->position.x -= m.v[0][2] * 100;
    this->position.y -= m.v[1][2] * 100;
    this->position.z -= m.v[2][2] * 100;
    CalcViewMatrix();
}

void Camera::moveBackward(void) {
    Matrix m = orientation.ToMatrix();
    this->position.x += m.v[0][2] * 100;
    this->position.y += m.v[1][2] * 100;
    this->position.z += m.v[2][2] * 100;
    CalcViewMatrix();
}

void Camera::moveStrafLeft(void) {
    Matrix m = orientation.ToMatrix();
    this->position.x -= m.v[0][0] * 100;
    this->position.y -= m.v[1][0] * 100;
    this->position.z -= m.v[2][0] * 100;
    CalcViewMatrix();
}

void Camera::moveStrafRight(void) {
    Matrix m = orientation.ToMatrix();
    this->position.x += m.v[0][0] * 100;
    this->position.y += m.v[1][0] * 100;
    this->position.z += m.v[2][0] * 100;
    CalcViewMatrix();
}
