#pragma once

#include <array>
#include <cmath>
#include <cstddef>
#include <optional>
#include <algorithm>
#include <vector>
#include <cstdint>

namespace xr {

struct OverlayPlacement {
    float widthMeters;
    float eyeHeightMeters;
    float distanceMeters;
};

struct WristPlacement {
    float widthMeters;
    float outMeters;
    float upMeters;
    float backMeters;
};

struct Vec3 {
    float x;
    float y;
    float z;
};

inline constexpr OverlayPlacement kDefaultPlacement{0.5f, 1.6f, 1.5f};
inline constexpr WristPlacement kWristPlacement{0.18f, 0.035f, 0.0f, 0.12f};

using Matrix34 = std::array<std::array<float, 4>, 3>;

struct Rect {
    float x;
    float y;
    float width;
    float height;
};

[[nodiscard]] constexpr Matrix34 StandingTransform(const OverlayPlacement& objPlacement) noexcept
{
    return {{
        {1.0f, 0.0f, 0.0f, 0.0f},
        {0.0f, 1.0f, 0.0f, objPlacement.eyeHeightMeters},
        {0.0f, 0.0f, 1.0f, -objPlacement.distanceMeters},
    }};
}

[[nodiscard]] constexpr Matrix34 WristTransform(const WristPlacement& objPlacement) noexcept
{
    return {{
        {0.0f, 0.0f, -1.0f, -objPlacement.outMeters},
        {0.0f, -1.0f, 0.0f, objPlacement.upMeters},
        {-1.0f, 0.0f, 0.0f, objPlacement.backMeters},
    }};
}

[[nodiscard]] constexpr float OverlayHeightMeters(float fWidthMeters, std::uint32_t uPixelWidth, std::uint32_t uPixelHeight) noexcept
{
    return uPixelWidth == 0 ? 0.0f : fWidthMeters * static_cast<float>(uPixelHeight) / static_cast<float>(uPixelWidth);
}

[[nodiscard]] constexpr Rect FitRect(float fOuterWidth, float fOuterHeight, float fInnerWidth, float fInnerHeight, float fFill) noexcept
{
    if (fOuterWidth <= 0.0f || fOuterHeight <= 0.0f || fInnerWidth <= 0.0f || fInnerHeight <= 0.0f) {
        return {0.0f, 0.0f, 0.0f, 0.0f};
    }
    const float fScaleX = fOuterWidth * fFill / fInnerWidth;
    const float fScaleY = fOuterHeight * fFill / fInnerHeight;
    const float fScale = fScaleX < fScaleY ? fScaleX : fScaleY;
    const float fWidth = fInnerWidth * fScale;
    const float fHeight = fInnerHeight * fScale;
    return {(fOuterWidth - fWidth) * 0.5f, (fOuterHeight - fHeight) * 0.5f, fWidth, fHeight};
}

[[nodiscard]] inline Matrix34 RecenteredTransform(const Matrix34& matHmdPose, float fDistanceMeters) noexcept
{
    float fFx = -matHmdPose[0][2];
    float fFz = -matHmdPose[2][2];
    const float fLength = std::sqrt(fFx * fFx + fFz * fFz);
    if (fLength < 1e-4f) {
        fFx = 0.0f;
        fFz = -1.0f;
    } else {
        fFx /= fLength;
        fFz /= fLength;
    }
    const float fZx = -fFx;
    const float fZz = -fFz;
    return {{
        {fZz, 0.0f, fZx, matHmdPose[0][3] + fFx * fDistanceMeters},
        {0.0f, 1.0f, 0.0f, matHmdPose[1][3]},
        {-fZx, 0.0f, fZz, matHmdPose[2][3] + fFz * fDistanceMeters},
    }};
}

[[nodiscard]] constexpr Vec3 operator+(const Vec3& vA, const Vec3& vB) noexcept { return {vA.x + vB.x, vA.y + vB.y, vA.z + vB.z}; }
[[nodiscard]] constexpr Vec3 operator-(const Vec3& vA, const Vec3& vB) noexcept { return {vA.x - vB.x, vA.y - vB.y, vA.z - vB.z}; }
[[nodiscard]] constexpr Vec3 operator*(const Vec3& vA, float fS) noexcept { return {vA.x * fS, vA.y * fS, vA.z * fS}; }
[[nodiscard]] constexpr float Dot(const Vec3& vA, const Vec3& vB) noexcept { return vA.x * vB.x + vA.y * vB.y + vA.z * vB.z; }
[[nodiscard]] constexpr Vec3 Cross(const Vec3& vA, const Vec3& vB) noexcept
{
    return {vA.y * vB.z - vA.z * vB.y, vA.z * vB.x - vA.x * vB.z, vA.x * vB.y - vA.y * vB.x};
}

[[nodiscard]] inline Vec3 Normalize(const Vec3& vV) noexcept
{
    const float fLength = std::sqrt(Dot(vV, vV));
    return fLength > 1e-6f ? vV * (1.0f / fLength) : Vec3{0.0f, 0.0f, -1.0f};
}

[[nodiscard]] constexpr Vec3 Column(const Matrix34& matM, std::size_t nC) noexcept
{
    return {matM[0][nC], matM[1][nC], matM[2][nC]};
}

[[nodiscard]] constexpr Matrix34 Compose(const Matrix34& matA, const Matrix34& matB) noexcept
{
    Matrix34 matR{};
    for (std::size_t nRow = 0; nRow < 3; ++nRow) {
        for (std::size_t nCol = 0; nCol < 4; ++nCol) {
            float fV = nCol == 3 ? matA[nRow][3] : 0.0f;
            for (std::size_t nInner = 0; nInner < 3; ++nInner) {
                fV += matA[nRow][nInner] * matB[nInner][nCol];
            }
            matR[nRow][nCol] = fV;
        }
    }
    return matR;
}

struct Ray {
    Vec3 origin;
    Vec3 direction;
};

[[nodiscard]] inline Ray PointerRay(const Matrix34& matPose) noexcept
{
    return {Column(matPose, 3), Normalize(Column(matPose, 2) * -1.0f)};
}

struct OverlayHit {
    float u;
    float v;
    float distance;
    Vec3 point;
};

[[nodiscard]] inline std::optional<OverlayHit> IntersectOverlay(const Matrix34& matOverlay, float fWidthMeters, float fHeightMeters, const Ray& objRay,
                                                                float fMaxDistance) noexcept
{
    const Vec3 vNormal = Normalize(Column(matOverlay, 2));
    const Vec3 vCenter = Column(matOverlay, 3);
    const Vec3 vDir = Normalize(objRay.direction);
    const float fDenom = Dot(vDir, vNormal);
    if (std::abs(fDenom) < 1e-5f || fWidthMeters <= 0.0f || fHeightMeters <= 0.0f) {
        return std::nullopt;
    }
    const float fT = Dot(vCenter - objRay.origin, vNormal) / fDenom;
    if (fT < 0.0f || fT > fMaxDistance) {
        return std::nullopt;
    }
    const Vec3 vPoint = objRay.origin + vDir * fT;
    const Vec3 vLocal = vPoint - vCenter;
    const float fU = Dot(vLocal, Normalize(Column(matOverlay, 0))) / fWidthMeters + 0.5f;
    const float fV = 0.5f - Dot(vLocal, Normalize(Column(matOverlay, 1))) / fHeightMeters;
    if (fU < 0.0f || fU > 1.0f || fV < 0.0f || fV > 1.0f) {
        return std::nullopt;
    }
    return OverlayHit{fU, fV, fT, vPoint};
}

[[nodiscard]] inline Matrix34 CursorPose(const Matrix34& matOverlay, const Vec3& vPoint, float fLiftMeters) noexcept
{
    Matrix34 matR = matOverlay;
    const Vec3 vAt = vPoint + Normalize(Column(matOverlay, 2)) * fLiftMeters;
    matR[0][3] = vAt.x;
    matR[1][3] = vAt.y;
    matR[2][3] = vAt.z;
    return matR;
}

inline constexpr float kFacingThreshold = 0.5f;
inline constexpr float kFadeSeconds = 0.25f;

[[nodiscard]] inline bool IsFacing(const Matrix34& matOverlay, const Vec3& vEye, float fThreshold) noexcept
{
    const Vec3 vToEye = vEye - Column(matOverlay, 3);
    if (Dot(vToEye, vToEye) < 1e-8f) {
        return false;
    }
    return Dot(Normalize(Column(matOverlay, 2)), Normalize(vToEye)) >= fThreshold;
}

[[nodiscard]] constexpr float StepFade(float fCurrent, bool bVisible, float fDtSeconds, float fFadeSeconds) noexcept
{
    const float fTarget = bVisible ? 1.0f : 0.0f;
    if (fFadeSeconds <= 0.0f) {
        return fTarget;
    }
    const float fStep = fDtSeconds / fFadeSeconds;
    const float fNext = fCurrent < fTarget ? fCurrent + fStep : fCurrent - fStep;
    return fCurrent < fTarget ? (fNext > fTarget ? fTarget : fNext) : (fNext < fTarget ? fTarget : fNext);
}

[[nodiscard]] inline bool IsNear(const Vec3& vA, const Vec3& vB, float fMeters) noexcept
{
    const Vec3 vD{vA.x - vB.x, vA.y - vB.y, vA.z - vB.z};
    return vD.x * vD.x + vD.y * vD.y + vD.z * vD.z < fMeters * fMeters;
}

inline constexpr float kMinPanelWidth = 0.05f;
inline constexpr float kMaxPanelWidth = 6.0f;

[[nodiscard]] inline float PinchWidth(float fStartWidth, float fStartDistance, float fDistance) noexcept
{
    if (fStartDistance < 0.02f) {
        return std::clamp(fStartWidth, kMinPanelWidth, kMaxPanelWidth);
    }
    return std::clamp(fStartWidth * fDistance / fStartDistance, kMinPanelWidth, kMaxPanelWidth);
}

[[nodiscard]] inline float Distance(const Vec3& vA, const Vec3& vB) noexcept
{
    const Vec3 vD{vA.x - vB.x, vA.y - vB.y, vA.z - vB.z};
    return std::sqrt(vD.x * vD.x + vD.y * vD.y + vD.z * vD.z);
}

inline constexpr float kPi = 3.14159265358979f;

[[nodiscard]] constexpr Matrix34 Identity() noexcept
{
    return {{{1.0f, 0.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 1.0f, 0.0f}}};
}

[[nodiscard]] constexpr Matrix34 InverseRigid(const Matrix34& matM) noexcept
{
    Matrix34 matR{};
    for (std::size_t nRow = 0; nRow < 3; ++nRow) {
        for (std::size_t nCol = 0; nCol < 3; ++nCol) {
            matR[nRow][nCol] = matM[nCol][nRow];
        }
    }
    for (std::size_t nRow = 0; nRow < 3; ++nRow) {
        matR[nRow][3] = -(matR[nRow][0] * matM[0][3] + matR[nRow][1] * matM[1][3] + matR[nRow][2] * matM[2][3]);
    }
    return matR;
}

[[nodiscard]] inline Matrix34 YawFrame(const Matrix34& matPose, float fOriginHeight) noexcept
{
    float fFx = -matPose[0][2];
    float fFz = -matPose[2][2];
    const float fLength = std::sqrt(fFx * fFx + fFz * fFz);
    if (fLength < 1e-4f) {
        fFx = 0.0f;
        fFz = -1.0f;
    } else {
        fFx /= fLength;
        fFz /= fLength;
    }
    return {{{-fFz, 0.0f, -fFx, matPose[0][3]}, {0.0f, 1.0f, 0.0f, fOriginHeight}, {fFx, 0.0f, -fFz, matPose[2][3]}}};
}

[[nodiscard]] inline Matrix34 Translate(const Matrix34& matM, const Vec3& vLocalOffset) noexcept
{
    Matrix34 matR = matM;
    const Vec3 vT = Column(matM, 0) * vLocalOffset.x + Column(matM, 1) * vLocalOffset.y + Column(matM, 2) * vLocalOffset.z;
    matR[0][3] += vT.x;
    matR[1][3] += vT.y;
    matR[2][3] += vT.z;
    return matR;
}

[[nodiscard]] inline float CurvatureRadius(float fWidthMeters, float fCurvature) noexcept
{
    return fCurvature > 1e-4f ? fWidthMeters / (2.0f * kPi * fCurvature) : 0.0f;
}

[[nodiscard]] inline std::optional<OverlayHit> IntersectCurvedOverlay(const Matrix34& matOverlay, float fWidthMeters, float fHeightMeters, float fCurvature,
                                                                      const Ray& objRay, float fMaxDistance) noexcept
{
    if (fCurvature <= 1e-4f) {
        return IntersectOverlay(matOverlay, fWidthMeters, fHeightMeters, objRay, fMaxDistance);
    }
    const Matrix34 matToLocal = InverseRigid(matOverlay);
    const Vec3 vO{Dot({matToLocal[0][0], matToLocal[0][1], matToLocal[0][2]}, objRay.origin) + matToLocal[0][3],
                 Dot({matToLocal[1][0], matToLocal[1][1], matToLocal[1][2]}, objRay.origin) + matToLocal[1][3],
                 Dot({matToLocal[2][0], matToLocal[2][1], matToLocal[2][2]}, objRay.origin) + matToLocal[2][3]};
    const Vec3 vDw = Normalize(objRay.direction);
    const Vec3 vD{Dot({matToLocal[0][0], matToLocal[0][1], matToLocal[0][2]}, vDw), Dot({matToLocal[1][0], matToLocal[1][1], matToLocal[1][2]}, vDw),
                 Dot({matToLocal[2][0], matToLocal[2][1], matToLocal[2][2]}, vDw)};
    const float fR = CurvatureRadius(fWidthMeters, fCurvature);
    const float fCz = fR;
    const float fA = vD.x * vD.x + vD.z * vD.z;
    if (fA < 1e-8f) {
        return std::nullopt;
    }
    const float fB = 2.0f * (vO.x * vD.x + (vO.z - fCz) * vD.z);
    const float fC = vO.x * vO.x + (vO.z - fCz) * (vO.z - fCz) - fR * fR;
    const float fDisc = fB * fB - 4.0f * fA * fC;
    if (fDisc < 0.0f) {
        return std::nullopt;
    }
    const float fSq = std::sqrt(fDisc);
    const float fHalfAngle = fWidthMeters / (2.0f * fR);
    for (const float fT : {(-fB - fSq) / (2.0f * fA), (-fB + fSq) / (2.0f * fA)}) {
        if (fT < 0.0f || fT > fMaxDistance) {
            continue;
        }
        const Vec3 vP = vO + vD * fT;
        const float fTheta = std::atan2(vP.x, fCz - vP.z);
        if (fCz - vP.z <= 0.0f || std::abs(fTheta) > fHalfAngle) {
            continue;
        }
        const float fU = 0.5f + fTheta * fR / fWidthMeters;
        const float fV = 0.5f - vP.y / fHeightMeters;
        if (fV < 0.0f || fV > 1.0f) {
            continue;
        }
        return OverlayHit{fU, fV, fT, objRay.origin + vDw * fT};
    }
    return std::nullopt;
}

[[nodiscard]] inline Matrix34 CurvedCursorPose(const Matrix34& matOverlay, float fWidthMeters, float fCurvature, float fU, const Vec3& vPoint,
                                               float fLiftMeters) noexcept
{
    if (fCurvature <= 1e-4f) {
        return CursorPose(matOverlay, vPoint, fLiftMeters);
    }
    const float fR = CurvatureRadius(fWidthMeters, fCurvature);
    const float fTheta = (fU - 0.5f) * fWidthMeters / fR;
    const float fC = std::cos(fTheta);
    const float fS = std::sin(fTheta);
    const Matrix34 matLocal{{{fC, 0.0f, -fS, 0.0f}, {0.0f, 1.0f, 0.0f, 0.0f}, {fS, 0.0f, fC, 0.0f}}};
    Matrix34 matOut = Compose(matOverlay, matLocal);
    const Vec3 vAt = vPoint + Column(matOut, 2) * fLiftMeters;
    matOut[0][3] = vAt.x;
    matOut[1][3] = vAt.y;
    matOut[2][3] = vAt.z;
    return matOut;
}

struct PanelSize {
    float width;
    float height;
};

[[nodiscard]] inline std::vector<Matrix34> GridLayout(const Matrix34& matHead, const std::vector<PanelSize>& vecPanels, float fDistance, float fSpacing)
{
    std::vector<Matrix34> vecPoses;
    if (vecPanels.empty()) {
        return vecPoses;
    }
    const std::size_t nColumns = static_cast<std::size_t>(std::ceil(std::sqrt(static_cast<float>(vecPanels.size()))));
    const std::size_t nRows = (vecPanels.size() + nColumns - 1) / nColumns;
    float fCellW = 0.0f;
    float fCellH = 0.0f;
    for (const PanelSize& objP : vecPanels) {
        fCellW = std::max(fCellW, objP.width);
        fCellH = std::max(fCellH, objP.height);
    }
    fCellW += fSpacing;
    fCellH += fSpacing;
    const Matrix34 matFrame = YawFrame(matHead, matHead[1][3]);
    for (std::size_t nIndex = 0; nIndex < vecPanels.size(); ++nIndex) {
        const std::size_t nRow = nIndex / nColumns;
        const std::size_t nCol = nIndex % nColumns;
        const std::size_t nInRow = nRow + 1 == nRows ? vecPanels.size() - nRow * nColumns : nColumns;
        const float fX = (static_cast<float>(nCol) - (static_cast<float>(nInRow) - 1.0f) * 0.5f) * fCellW;
        const float fY = ((static_cast<float>(nRows) - 1.0f) * 0.5f - static_cast<float>(nRow)) * fCellH;
        vecPoses.push_back(Translate(matFrame, {fX, fY, -fDistance}));
    }
    return vecPoses;
}

}
