#pragma once

#include "sf64math.h"
#include <libultraship.h>

#ifdef __cplusplus

#include <unordered_map>

std::unordered_map<Mtx*, MtxF> FrameInterpolation_Interpolate(float step);

// @ar: OtherCamera.cpp: the matrices of what faces the viewer, as the other camera needs them, and what it's told for that
const std::unordered_map<Mtx*, MtxF>& FrameInterpolation_OtherCamera();
// @ar: takes what's only for the player out of a picture: puts these matrices into those that it's drawn with
void FrameInterpolation_LeaveOut(std::unordered_map<Mtx*, MtxF>& from);
void OtherCamera_NewStep();
void OtherCamera_Rotate(const Matrix* matrix, u32 coord, f32 value);
void OtherCamera_Pop(const Matrix* top);
void OtherCamera_Finished(const MtxF* matrix, Mtx* to);

extern "C" {

#endif

void FrameInterpolation_ShouldInterpolateFrame(bool shouldInterpolate);

void FrameInterpolation_StartRecord(void);

void FrameInterpolation_StopRecord(void);

// @coop: leave the HUD out of frame smoothing (as single player does) while keeping the rest of the recording
bool FrameInterpolation_PauseRecord(void);
void FrameInterpolation_ResumeRecord(bool wasRecording);

void FrameInterpolation_RecordMarker(const char* file, int line);

void FrameInterpolation_RecordOpenChild(const void* a, int b);

void FrameInterpolation_RecordCloseChild(void);

void FrameInterpolation_DontInterpolateCamera(void);

int FrameInterpolation_GetCameraEpoch(void);

void FrameInterpolation_RecordActorPosRotMatrix(void);

void FrameInterpolation_RecordMatrixPush(Matrix** mtx);

void FrameInterpolation_RecordMatrixPop(Matrix** mtx);

void FrameInterpolation_RecordMatrixMult(Matrix* matrix, MtxF* mf, u8 mode);

void FrameInterpolation_RecordMatrixTranslate(Matrix* matrix, f32 x, f32 y, f32 z, u8 mode);

void FrameInterpolation_RecordMatrixScale(Matrix* matrix, f32 x, f32 y, f32 z, u8 mode);

void FrameInterpolation_RecordMatrixRotate1Coord(Matrix* matrix, u32 coord, f32 value, u8 mode);

void FrameInterpolation_RecordMatrixMtxFToMtx(MtxF* src, Mtx* dest);

// The matrix recorded last belongs to a star in a sky that goes round: what leaves it at one side comes in at the other.
// Its place there, as a part of the sky's width and height
// @ar: For a second camera beside the player's eyes (the live view, VRLive.h): what always faces the viewer is turned by
// these angles now (radians, as in Matrix_RotateY(-yaw) and Matrix_RotateX(pitch); rounded: the same, after they have been
// degrees in between), and would be turned by those for the other one. WatchOther: whether there is one in this step
void FrameInterpolation_Facing(f32 yaw, f32 pitch, f32 roundedYaw, f32 roundedPitch, f32 otherYaw, f32 otherPitch);
void FrameInterpolation_WatchOther(bool on);
// @ar: What's drawn until this is called with false is only for the player: other cameras in the room don't show it
void FrameInterpolation_OnlyForPlayer(bool on);
void FrameInterpolation_RecordPlaceInSky(f32 x, f32 y);

void FrameInterpolation_RecordMatrixToMtx(Mtx* dest, char* file, s32 line);

void FrameInterpolation_RecordMatrixReplaceRotation(MtxF* mf);

void FrameInterpolation_RecordMatrixRotateAxis(f32 angle, Vec3f* axis, u8 mode);

void FrameInterpolation_RecordSkinMatrixMtxFToMtx(MtxF* src, Mtx* dest);

void FrameInterpolation_RecordMatrixMultVec3f(Matrix* matrix, Vec3f src, Vec3f dest);

void FrameInterpolation_RecordMatrixMultVec3fNoTranslate(Matrix* matrix, Vec3f src, Vec3f dest);

#ifdef __cplusplus
}
#endif