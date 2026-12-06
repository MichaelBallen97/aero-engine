#pragma once
// Aero Engine — engine::Camera (task 1.3.3): a reflected perspective-camera component, plus the
// view and projection matrices a renderer reads. Perspective-only by decision (D2): orthographic
// has no consumer until Phase 2/7 and arrives, if ever, as an additive OrthographicCamera.
//
// REFLECTION: every field is float (the reflectable subset), so all three consumers serialize with
// ZERO skips/warnings — pinned by reflect-gen.components_engine_camera and by the generated
// meta/JSON artifacts compiled into aero_reflect_meta_test / aero_reflect_json_test. fovYRadians
// (task 2.2.2) carries an AERO_RANGE the inspector uses to clamp and slide it; nearPlane/farPlane
// carry none (D19 — see the field comment below).
//
// The projection is RIGHT-HANDED, -Z forward, Y-up, clip Z in [0,1], fovY in RADIANS (ADR-005 /
// math/transform.hpp). Do NOT Y-flip for Vulkan — SDL_GPU converts behind the scenes.

#include <aero/core/math.hpp>            // Mat4, inverse, perspective, radians
#include <aero/reflect/annotations.hpp>  // AERO_COMPONENT
#include <aero/scene/entity.hpp>         // Entity (viewMatrix parameter)

#include <cstdint>
#include <string_view>
#include <type_traits>

namespace engine {

// Declared, not included: viewMatrix takes a World by reference and never needs its definition
// (identical pattern to transform.hpp). MUST stay `class` to match world.hpp.
class World;

// A perspective camera's lens. The VIEW transform (where the eye is) comes from the entity's
// Transform via viewMatrix(); this component holds only the projection parameters. Plain reflected
// data — mutate freely through World::get<Camera>().
//
// nearPlane/farPlane, NOT near/far: <windows.h> #defines near/far as empty macros (D8).
struct AERO_COMPONENT Camera {
    // Bounds in RADIANS (~1deg..179deg), chosen so the projection never degenerates (fov in
    // (0, pi)). D17: no unit conversion -- the UI edits radians here (task 2.2.2).
    float fovYRadians AERO_RANGE(0.0175f, 3.1241f) = radians(60.0f);  // vertical fov, RADIANS (ADR-005 D6)
    // nearPlane/farPlane get NO range: "min > 0" cannot be expressed by a two-sided bound, and
    // inventing an upper limit would be false UI (D19). A one-sided grammar is future scope.
    float nearPlane = 0.1f;  // > 0; must be < farPlane (not validated — D11)
    float farPlane = 100.0f;

    bool operator==(const Camera&) const = default;  // EXACT (Transform's E11 rationale)
};

static_assert(std::is_trivially_copyable_v<Camera>);
static_assert(std::is_standard_layout_v<Camera>);
static_assert(std::is_aggregate_v<Camera>);
static_assert(sizeof(Camera) == 3 * sizeof(float));  // no padding

// perspective(fovYRadians, aspect, nearPlane, farPlane). aspect (width/height) is supplied by the
// viewport each frame, never stored (D4). Unvalidated by design (D11), exactly as localMatrix never
// validates a Transform: a Debug build asserts in engine::perspective on aspect <= 0,
// nearPlane <= 0 or farPlane <= nearPlane, and in GLM on aspect == FLT_EPSILON. A caller that cannot
// guarantee a drawable camera calls checkCamera instead, which refuses every one of those inputs.
[[nodiscard]] Mat4 projectionMatrix(const Camera& camera, float aspect);

// inverse(worldMatrix(world, entity)) — the view matrix of the entity treated as a camera. Depends
// only on the hierarchy, NOT on any Camera component (D5): the view transform is about where the
// eye IS. A dead/null/never-transformed entity, and a moved-from World, yield worldMatrix ==
// identity, so viewMatrix == identity, silently (a polling path, not an error path — matches
// worldMatrix). A zero-scale camera makes worldMatrix singular and inverse() produces inf/NaN: out
// of contract (a camera should not be zero-scaled).
[[nodiscard]] Mat4 viewMatrix(const World& world, Entity entity);

// Why a Camera cannot be drawn, in the order checkCamera tests: the first refusal wins.
enum class CameraFault : std::uint8_t {
    None = 0,
    FieldOfView,
    NearPlane,
    FarPlane,
    Aspect,
    Pose,
    Projection,
};

// The verdict of checkCamera. `view` and `proj` are the matrices a renderer reads when `fault` is None,
// and Mat4::identity() on a refusal, so a caller that forgets the check still holds finite matrices.
struct CameraCheck {
    CameraFault fault = CameraFault::None;
    Mat4 view{};  // inverse(cameraWorld) when drawable; identity when refused
    Mat4 proj{};  // projectionMatrix(camera, aspect) when drawable; identity when refused
};

// Decides whether `camera`, posed at `cameraWorld` and drawn at `aspect`, yields finite matrices without
// tripping a Debug assert. The refusal order is FieldOfView, NearPlane, FarPlane, Aspect, Pose, Projection.
// Every test is the negation of an acceptance, so a NaN refuses. An aspect of exactly FLT_EPSILON is refused
// because GLM asserts on it in Debug although engine::perspective admits it. Pose covers a non-finite
// world and a singular one (a zero-scale ancestor: a finite world whose inverse is not). Projection covers
// a matrix that overflows although every field is finite (a denormal fov or aspect, or a far times near past FLT_MAX).
// Never logs and never asserts.
[[nodiscard]] CameraCheck checkCamera(const Camera& camera, const Mat4& cameraWorld, float aspect) noexcept;

// A short ASCII label for a fault ("drawable" for None). Not named toString: doctest's stringifier finds
// a toString by ADL and would change how every CHECK on the enum prints.
[[nodiscard]] std::string_view cameraFaultLabel(CameraFault fault) noexcept;

}  // namespace engine
