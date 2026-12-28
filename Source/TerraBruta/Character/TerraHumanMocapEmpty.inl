// Stands in for TerraHumanMocapData.inl so that the game compiles without it; terra.Mocap is then 0 and the computed gait is used.

struct FMocapClip { int32 First, Count; float Duration, Speed; int32 Cycles; float Offset; };
const FMocapClip MocapClips[] = {
    { 0, 2, 1.f, 1.f, 1, 0.f },
    { 0, 2, 1.f, 1.f, 1, 0.f },
    { 0, 2, 1.f, 1.f, 1, 0.f },
    { 0, 2, 1.f, 1.f, 1, 0.f },
    { 0, 2, 1.f, 1.f, 1, 0.f },
    { 0, 2, 1.f, 1.f, 1, 0.f },
    { 0, 2, 1.f, 1.f, 1, 0.f },
    { 0, 2, 1.f, 1.f, 1, 0.f },
    { 0, 2, 1.f, 1.f, 1, 0.f },
    { 0, 2, 1.f, 1.f, 1, 0.f },
    { 0, 2, 1.f, 1.f, 1, 0.f },
    { 0, 2, 1.f, 1.f, 1, 0.f },
    { 0, 2, 1.f, 1.f, 1, 0.f },
    { 0, 2, 1.f, 1.f, 1, 0.f },
    { 0, 2, 1.f, 1.f, 1, 0.f },
    { 0, 2, 1.f, 1.f, 1, 0.f },
    { 0, 2, 1.f, 1.f, 1, 0.f },
    { 0, 2, 1.f, 1.f, 1, 0.f },
    { 0, 2, 1.f, 1.f, 1, 0.f },
    { 0, 2, 1.f, 1.f, 1, 0.f },
};
const float MocapHipHeight = 0.96f;
const FVector3f MocapPelvisRef = { 0.f, 0.f, 0.96f };
const FVector3f MocapFootRef[2] = { { 0.f, -0.14f, 0.08f }, { 0.f, 0.14f, 0.08f } };
const FVector3f MocapBoneDir[19] = {};
const int16 MocapFrames[2][86] = {};
