// @ar: The live view (src/port/vr/VRLive.h) shows the miniature as a tablet beside the table sees it, while the player sees
// it with their own eyes. The game's commands are the same for both, except for one thing: what always faces the viewer
// (flames, explosions, flat asteroids) is turned towards the player's eyes in them. From the side it would look squashed.
// Here the matrices of all that are worked out once more, turned towards the tablet's camera. And what only helps the player
// to aim is left out there.

#include "FrameInterpolation.h"

#include <cmath>
#include <vector>

namespace {

using Matrix3 = double[3][3];

struct Angles {
    f32 yaw, pitch;
};

// A matrix of the game's stack that something was turned towards the viewer in, and all that comes after it there
struct Faced {
    const Matrix* at;
    double linear[3][3], place[3]; // the matrix before that
    Angles eyes, rounded, other;
    bool pitchToo;
    double change[3][3]; // turns whatever comes out of it, around that place
};

bool sWatching = false, sOnlyForPlayer = false;
Angles sEyes = {}, sOther = {};
Angles sRounded = {}; // the first ones, as the game has them after they have been degrees in between
std::vector<Faced> sFaced;
std::unordered_map<Mtx*, MtxF> sMatrices, sPlayers; // for the other camera; and what's only for the player

void Multiply(const Matrix3 a, const Matrix3 b, Matrix3 to) {
    for (int i = 0; i < 3; i++) {
        for (int j = 0; j < 3; j++) {
            to[i][j] = a[i][0] * b[0][j] + a[i][1] * b[1][j] + a[i][2] * b[2][j];
        }
    }
}

// Matrix_RotateX(pitch) after Matrix_RotateY(-yaw), as the game calls them
void Turn(const Angles& angles, bool pitchToo, Matrix3 to) {
    const double cy = cos(-angles.yaw), sy = sin(-angles.yaw);
    const double cx = pitchToo ? cos(angles.pitch) : 1.0, sx = pitchToo ? sin(angles.pitch) : 0.0;
    const Matrix3 y = { { cy, 0.0, -sy }, { 0.0, 1.0, 0.0 }, { sy, 0.0, cy } };
    const Matrix3 x = { { 1.0, 0.0, 0.0 }, { 0.0, cx, sx }, { 0.0, -sx, cx } };
    Multiply(x, y, to);
}

// The game's finished matrix is B * turn * before (it multiplies from the left). Wanted is B * otherTurn * before, that is
// the finished one times before^-1 * turn^-1 * otherTurn * before
void WorkOut(Faced& faced) {
    Matrix3 turn, other, way, half;
    Turn(faced.eyes, faced.pitchToo, turn);
    Turn(faced.other, faced.pitchToo, other);
    const Matrix3 back = { { turn[0][0], turn[1][0], turn[2][0] },
                           { turn[0][1], turn[1][1], turn[2][1] },
                           { turn[0][2], turn[1][2], turn[2][2] } };
    Multiply(back, other, way);

    const auto& m = faced.linear;
    const Matrix3 cofactors = {
        { m[1][1] * m[2][2] - m[1][2] * m[2][1], m[0][2] * m[2][1] - m[0][1] * m[2][2],
          m[0][1] * m[1][2] - m[0][2] * m[1][1] },
        { m[1][2] * m[2][0] - m[1][0] * m[2][2], m[0][0] * m[2][2] - m[0][2] * m[2][0],
          m[0][2] * m[1][0] - m[0][0] * m[1][2] },
        { m[1][0] * m[2][1] - m[1][1] * m[2][0], m[0][1] * m[2][0] - m[0][0] * m[2][1],
          m[0][0] * m[1][1] - m[0][1] * m[1][0] },
    };
    const double size = m[0][0] * cofactors[0][0] + m[0][1] * cofactors[1][0] + m[0][2] * cofactors[2][0];
    Matrix3 inverse;
    for (int i = 0; i < 3; i++) {
        for (int j = 0; j < 3; j++) {
            inverse[i][j] = (fabs(size) > 1e-30) ? cofactors[i][j] / size : 0.0;
        }
    }
    Multiply(inverse, way, half);
    Multiply(half, m, faced.change);
}

} // namespace

void FrameInterpolation_WatchOther(bool on) {
    sWatching = on;
    sFaced.clear();
}

void FrameInterpolation_Facing(f32 yaw, f32 pitch, f32 roundedYaw, f32 roundedPitch, f32 otherYaw, f32 otherPitch) {
    sEyes = { yaw, pitch };
    sRounded = { roundedYaw, roundedPitch };
    sOther = { otherYaw, otherPitch };
}

void FrameInterpolation_OnlyForPlayer(bool on) {
    sOnlyForPlayer = on;
}

const std::unordered_map<Mtx*, MtxF>& FrameInterpolation_OtherCamera() {
    return sMatrices;
}

void FrameInterpolation_LeaveOut(std::unordered_map<Mtx*, MtxF>& from) {
    for (const auto& [to, matrix] : sPlayers) {
        from[to] = matrix;
    }
}

void OtherCamera_NewStep() {
    sMatrices.clear();
    sPlayers.clear();
    sFaced.clear();
    sWatching = sOnlyForPlayer = false;
}

void OtherCamera_Rotate(const Matrix* matrix, u32 coord, f32 value) {
    if (!sWatching || (matrix != gGfxMatrix)) {
        return;
    }
    // (nearly the same isn't enough: when the viewer is right in front, that's all that isn't turned at all)
    if ((coord == 1) && ((value == -sEyes.yaw) || (value == -sRounded.yaw))) {
        while (!sFaced.empty() && (sFaced.back().at >= matrix)) {
            sFaced.pop_back();
        }
        Faced faced = { matrix };
        for (int i = 0; i < 3; i++) {
            for (int j = 0; j < 3; j++) {
                faced.linear[i][j] = matrix->m[i][j];
            }
            faced.place[i] = matrix->m[3][i];
        }
        faced.eyes = sEyes;
        faced.rounded = sRounded;
        faced.other = sOther;
        WorkOut(faced);
        sFaced.push_back(faced);
    } else if ((coord == 0) && !sFaced.empty() && (sFaced.back().at == matrix) && !sFaced.back().pitchToo &&
               ((value == sFaced.back().eyes.pitch) || (value == sFaced.back().rounded.pitch))) {
        sFaced.back().pitchToo = true;
        WorkOut(sFaced.back());
    }
}

// The stack's top goes back to this one
void OtherCamera_Pop(const Matrix* top) {
    while (!sFaced.empty() && (sFaced.back().at > top)) {
        sFaced.pop_back();
    }
}

void OtherCamera_Finished(const MtxF* matrix, Mtx* to) {
    if (sOnlyForPlayer) {
        // (all of it in one point: then there's nothing to be seen)
        MtxF& nothing = sPlayers[to];
        nothing = *matrix;
        for (int i = 0; i < 3; i++) {
            for (int j = 0; j < 3; j++) {
                nothing.mf[i][j] = 0.0f;
            }
        }
        if (sWatching) {
            sMatrices[to] = nothing;
        }
        return;
    }
    if (!sWatching || sFaced.empty()) {
        return;
    }
    const Faced& faced = sFaced.back();
    MtxF& turned = sMatrices[to];
    turned = *matrix;
    for (int i = 0; i < 4; i++) {
        double row[3];
        for (int j = 0; j < 3; j++) {
            row[j] = matrix->mf[i][j] - ((i == 3) ? faced.place[j] : 0.0);
        }
        for (int j = 0; j < 3; j++) {
            turned.mf[i][j] = (f32)(row[0] * faced.change[0][j] + row[1] * faced.change[1][j] +
                                    row[2] * faced.change[2][j] + ((i == 3) ? faced.place[j] : 0.0));
        }
    }
}
