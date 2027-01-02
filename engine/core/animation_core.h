#ifndef ANIMATION_CORE_H
#define ANIMATION_CORE_H

#include <stdint.h>
#include "math_core.h"
#include "resource_core.h"


#define MAX_BONES 128
#define MAX_BONE_INFLUENCE 4





// A single Vector keyframe on the timeline
typedef struct VectorKey
{
    float time;
    Vector3 value;
} VectorKey;


// A single Quaternion keyframe on the timeline
typedef struct QuaternionKey
{
    float time;
    Quaternion value;
} QuaternionKey;





// Represents the timeline for ONE specific bone
typedef struct AnimationChannel
{
    char bone_name[MAX_NAME_LENGTH];
    
    VectorKey* positions;
    uint32_t position_count;
    
    QuaternionKey* rotations;
    uint32_t rotation_count;
    
    VectorKey* scales;
    uint32_t scale_count;
} AnimationChannel;





// Represents a full animation
typedef struct AnimationClip
{
    char name[MAX_NAME_LENGTH];
    float duration_ticks;
    float ticks_per_second;
    
    AnimationChannel* channels;
    uint32_t channel_count;
} AnimationClip;





// Represents a single bone in the skeleton
typedef struct BoneInfo
{
    char name[MAX_NAME_LENGTH];
    Matrix4 inverse_bind; // The matrix that transforms a vertex from Mesh Space to Bone Space
} BoneInfo;





// One node of a complete skeleton
typedef struct SkeletonNode
{
    char name[MAX_NAME_LENGTH];
    Matrix4 default_local_transform;
    
    struct SkeletonNode* children;
    uint32_t child_count;
} SkeletonNode;





// The Skeleton Asset (Shared by all meshes in a model)
typedef struct Skeleton
{
    BoneInfo bones[MAX_BONES];
    uint32_t bone_count;

    SkeletonNode* root_node;
} Skeleton;





#endif // ANIMATION_CORE_H