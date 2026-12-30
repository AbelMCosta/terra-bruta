// Procedural models of the machines. Dimensions follow Source/TerraCore/Vehicle/VehicleSpec.cpp.
// Built once per type and shared by every machine of that type.
#pragma once

#include "CoreMinimal.h"
#include "TerraTypes.h"
#include "Vehicles/TerraMeshKit.h"

struct FTerraPartMesh
{
    terra::EPart Part = terra::EPart::Chassis;
    int32 Index = 0;
    FTerraMesh Mesh;
    FTerraMesh Detail; // bolts, hoses and the like: not drawn from afar
    // Outline seen from the side, for the display in the cab: lowest and highest point of slices along X, m.
    float SideFrom = 0.f, SideStep = 0.f;
    TArray<FVector2f> Side;
};

enum class ETerraRam : uint8 { Hydraulic, Shock, Hose }; // what is drawn between the two hinges

// Hydraulic cylinder: barrel hinged at A, rod hinged at B, each in the space of its part (metres).
struct FTerraRam
{
    terra::EPart PartA, PartB;
    FVector3f A, B;
    float Radius = 0.05f;
    float Barrel = 0.7f;
    // Rocker linkage, all in the XZ plane at y = 0: the rod turns a rocker hinged at Rocker in part A, whose far pin drives B through a push link.
    // Parts (LinkPart, 1) and (LinkPart, 2) draw the two, each from its own first pin along +X. Crank 0: the rod holds B itself.
    FVector3f Rocker = FVector3f::ZeroVector;
    float Crank = 0.f, Push = 0.f; // lengths, m
    float Bend = 1.f;              // which side of the line rocker - B the far pin is on
    FVector2f RamEnd = FVector2f::ZeroVector; // eye of the rod on the rocker: along it, and to its left
    terra::EPart LinkPart = terra::EPart::Chassis;
    bool bBase = false; // the barrel is hinged on Base, not on part A
    terra::EPart Base = terra::EPart::Chassis;
    ETerraRam Style = ETerraRam::Hydraulic;
};

struct FTerraLamp
{
    terra::EPart Part = terra::EPart::Chassis;
    FVector3f Pos;
    float Pitch = -8.f, Yaw = 0.f; // degrees
    float Power = 2.4f;            // lux in the middle of the beam, close by
    float Cone = 50.f;             // degrees from the middle to the edge of the beam
};

// Beam or axle that follows two wheels: its part is drawn in the space of part 0 of its frame, with the wheel centres at A and B.
struct FTerraLink
{
    terra::EPart Frame = terra::EPart::Chassis;
    int32 Index = 1;
    int32 WheelA = 0, WheelB = 1;
    FVector3f A, B;
};

struct FTerraTrack
{
    bool bUsed = false;
    float HalfLength = 1.6f; // idler to sprocket, half
    float Radius = 0.4f;     // of the pins; the shoes stick out by Height
    float Side = 1.f;        // y of the centre line
    float Width = 0.6f;
    float Pitch = 0.2f;
    float Grouser = 0.06f;
};

// Control of the cab that moves with what the driver gives: joystick, steering wheel or pedal, drawn about its own pivot.
enum class ETerraGive : uint8 { None, Throttle, Gas, Brake, Steer, Tool0, Tool1, Tool2, Tool3, LeftTrack, RightTrack, Door };
struct FTerraLever
{
    struct FTurn { ETerraGive Give = ETerraGive::None; FVector3f Axis = FVector3f::ZeroVector; float Angle = 0.f; }; // degrees at full input
    terra::EPart Frame = terra::EPart::Chassis;
    FVector3f Pivot = FVector3f::ZeroVector;
    FRotator3f Rest = FRotator3f::ZeroRotator;
    TArray<FTurn> Turns;
    FTerraMesh Mesh;
};

// Where a hand or a foot of the driver belongs: on a lever, or on a fixed part (Lever -1). The one source for mesh and pose.
struct FTerraGrip
{
    bool bUsed = false;
    int32 Lever = INDEX_NONE;
    terra::EPart Frame = terra::EPart::Chassis; // when it is not on a lever
    FVector3f Pos = FVector3f::ZeroVector;      // middle of the grip, or the sole under the ankle
    FVector3f Along = FVector3f(1.f, 0.f, 0.f); // where the knuckles or the toes point
    FVector3f Palm = FVector3f(0.f, 0.f, -1.f); // where the palm faces; for feet the sole
    float Follow = 1.f;                         // share of the turn of the lever that the wrist takes over
};

// Live screen. Page 0 is the machine display, 1 the instruments, 2 the small one of the motorbike, 3 the upright display.
struct FTerraScreen
{
    terra::EPart Frame = terra::EPart::Chassis;
    int32 Page = 0;
    FVector3f Centre = FVector3f::ZeroVector;
    float Tilt = 0.f, Yaw = 180.f, Roll = 0.f; // degrees: elevation and direction of the face, turn about its middle
    FVector2f Half = FVector2f(0.14f, 0.082f);
};

struct FTerraVehicleModel
{
    TArray<TUniquePtr<FTerraLever>> Levers;
    FTerraGrip Hands[2], Feet[2]; // left, right
    // Way up on the left side, m, in the space of a part: treads from the ground up, holds of the grab rails from low to high.
    struct FWay { terra::EPart Frame; FVector3f Pos; };
    TArray<FWay> Steps, Holds;
    TArray<FTerraScreen> Screens;
    // First person: metres behind and above the eyes, degrees wider than the setting of the player, and the pitch it starts with.
    float ViewBack = 0.f, ViewUp = 0.f, ViewWide = 0.f, ViewPitch = -17.f;
    FVector3f Edge = FVector3f::ZeroVector; // middle of the cutting edge in the space of the blade or bucket
    TArray<TUniquePtr<FTerraPartMesh>> Parts;
    TArray<FTerraRam> Rams;
    TArray<FTerraLink> Links;
    TArray<FTerraLamp> Lamps;
    FTerraTrack Track;
    bool bMoto = false;  // the motocross bike: its own materials, finer distance steps, a drive chain on the sprockets
    terra::EPart ExhaustPart = terra::EPart::Chassis;
    FVector3f Gate = FVector3f::ZeroVector; // hinge of part Bed 1 in the bed, m
    FVector3f Exhaust = FVector3f::ZeroVector; // zero = no engine
    FVector3f Eye = FVector3f(0.05f, 0.f, 0.72f); // from the seat (hips)
    float Orbit = 9.f;                            // m, default camera distance
    terra::EPart RoofPart = terra::EPart::Chassis; // closed cab, in the space of this part, m: no rain falls through it
    FBox3f Roof = FBox3f(ForceInit);              // from the floor to the top of the roof; not valid: open to the sky

    FTerraMesh& Add(terra::EPart Part, int32 Index = 0, float GroundZ = 0.f)
    {
        TUniquePtr<FTerraPartMesh>& P = Parts.Add_GetRef(MakeUnique<FTerraPartMesh>());
        P->Part = Part;
        P->Index = Index;
        P->Mesh.GroundZ = P->Detail.GroundZ = GroundZ;
        return P->Mesh;
    }
    FTerraMesh& Detail() { return Parts.Last()->Detail; } // of the part added last
};

const FTerraVehicleModel& TerraVehicleModel(ETerraVehicle Type); // any thread
const FTerraMesh& TerraTrackShoe(ETerraVehicle Type);             // any thread

// Truck body, V-shaped: narrow belly between the rear wheels, flaring over them. Heights above the hinge, m.
constexpr float TerraTruckFloor = 0.10f, TerraTruckTop = 1.70f;
float TerraTruckHalf(float Z); // half width inside
float TerraTruckRise(float X); // how much the tail chute lifts the floor
// The core works with a rectangular body of the same volume: height above the (raised) floor at which the V holds as much as the box at Depth.
float TerraTruckFill(float Depth, float Rise);

namespace TerraParts
{
using terra::EPart;
enum class ETyre : uint8 { Loader, Truck, Roller, Trailer };
using V2 = FVector2f;
using V3 = FVector3f;

// Centre at the origin, axle along Y, outer face towards +Y * Out.
void Wheel(FTerraMesh& M, ETyre Kind, float Radius, float Width, float Out);
struct FCab
{
    V3 Centre, Half;
    float Seat = 0.f;        // x of the seat
    float SeatZ = 0.f;       // height of the hips
    float SeatY = 0.f;
};
void CabInterior(FTerraMesh& M, const FCab& C); // floor, seat, lining
// Everything the driver works with, laid out from the hips: levers or steering wheel, pedals, consoles, instruments, display.
struct FCockpit
{
    EPart Frame = EPart::Chassis;
    V3 Hips = V3::ZeroVector;
    float Floor = 0.f;             // top of the mat
    float Front = 0.75f;           // inside of the front wall, from the hips
    bool bWheel = true;            // steering wheel for the left hand and one lever for the right; otherwise two levers
    float WheelZ = 0.23f;          // hub above the hips
    bool bTravel = false;          // both pedals drive the tracks
    bool bGauges = true;           // instruments on a stand ahead of the driver
    bool bTablet = false;          // small upright display by the right pillar instead of the wide one
    V3 Tablet = V3(0.80f, 0.335f, 0.31f); // its middle, from the hips
    TFunction<V2(float)> Room;     // at a height in the space of the frame: x of the windscreen and half the width between the side panes. The tablet stays inside
    float TabletRoll = 0.f;        // degrees; takes back the lean a wide view gives to things at its side
    V3 Mount = V3(0.95f, 0.405f, 0.29f); // where its arm ends, from the hips
    float FeetAt = 0.f, FeetWide = 0.125f; // heels: ahead of the hips (0: by the depth of the cab) and to each side
    V3 Lever = V3::ZeroVector;     // consoles and levers further ahead and up than the armrest, m
    float ScreenYaw = 28.f, ScreenFall = 27.f, ScreenFar = 0.60f; // display: to the right and down from the eyes, degrees; distance, m
    TArray<FTerraLever::FTurn> Left, Right; // what the levers do
};
void Cockpit(FTerraVehicleModel& V, FTerraMesh& M, FTerraMesh& D, const FCockpit& C);
// Closed wide cab with raked panes, thick pillars and a door cut round the mudguard. Origin on the ground, front at +X.
struct FWideCab
{
    // Top of the mat and inside of the front wall, for Cockpit.
    float Mat() const { return Floor + 0.106f; }
    float Reach() const { return Front - 0.05f - Hips.X; }
    V2 Room(float Z) const // x of the raked windscreen and half the width between the side panes, both on the inside
    {
        return V2(Front - 0.26f * FMath::Clamp((Z - Screen) / (Top - Screen), 0.f, 1.f) - 0.010f, Half - 0.09f * FMath::Clamp((Z - Waist) / (Top - Waist), 0.f, 1.f) - 0.12f);
    }
    float Rear = 1.52f, Front = 2.96f;      // x at the waist
    float Half = 1.06f;                     // y at the waist
    float Floor = 1.52f, Waist = 2.04f, Top = 3.28f;
    float Screen = 2.44f;                   // lower edge of the windscreen
    float Guard = 1.90f;                    // top of the mudguard the door clears
    V3 Hips = V3(2.12f, 0.f, 2.14f);
};
// Dark louvred panel let into a surface: A-B lower edge, C above B, E above A.
void Louvres(FTerraMesh& M, FTerraMesh& D, const V3& A, const V3& B, const V3& C, const V3& E, const V3& Out, int32 Slats);
TArray<V3> WideCab(FTerraVehicleModel& V, FTerraMesh& M, FTerraMesh& D, const FWideCab& C);
// The left door as a control of its own, hinged at Pivot; build it in the space of the cab with a scope at -Pivot. Angle: wide open, degrees.
FTerraMesh& HingedDoor(FTerraVehicleModel& V, EPart Frame, const V3& Pivot, float Angle); // gives the holds of the left side: grab rail low and high, handle inside the front pillar
void LineWideCab(FTerraMesh& M, FTerraMesh& D, FTerraMesh& Door, const FWideCab& C, TFunctionRef<V3(float, float, float)> Side, TFunctionRef<float(float)> Front); // inside of the walls; Side and Front give its shape
void Overhead(FTerraMesh& M, FTerraMesh& D, float X, float Y0, float Half, float Z); // panel under the roof behind the windscreen: radio, lamp, switches, sun blind
// Earthmover tyre: round shoulders, curved bars wrapping into the side wall, deep painted rim, planetary hub and mud.
void EarthWheel(FTerraMesh& M, FTerraMesh& D, float Radius, float Width, float Out, float Dish);
void Seat(FTerraMesh& M, const V3& Hips);
void Lamp(FTerraMesh& M, const V3& Pos, float Yaw, float Size = 0.07f, bool bFins = true); // no fins when built in
void TailLamp(FTerraMesh& M, const V3& Pos);
void Exhaust(FTerraMesh& M, const V3& Base, float Height);
void Rail(FTerraMesh& M, const TArray<V3>& Path, float Radius = 0.016f);
void Ladder(FTerraMesh& M, const V3& Bottom, const V3& Top, float HalfWidth, int32 Steps);
void Mirror(FTerraMesh& M, const V3& Root, float Side);
// Engine cover: inner body, separate doors with 8 mm gaps, hinges, latches, louvres and roof panel.
void Hood(FTerraMesh& M, const V3& Centre, const V3& Half, int32 Doors);
void Tank(FTerraMesh& M, const V3& Centre, const V3& Half, float Side);
// Bucket shell from its cross-section (lip first), with side plates, wear strips and welds.
void Shell(FTerraMesh& M, const TArray<V2>& Section, float Width, float Thickness);
void Tooth(FTerraMesh& M, const V3& Tip, float Pitch, float Scale = 1.f);
void Plate(FTerraMesh& M, const TArray<V2>& Outline, float Y, float Thickness, float Bevel = 0.008f);
// Welded box section along X between an upper and a lower line.
void BoxArm(FTerraMesh& M, const TArray<V2>& Top, const TArray<V2>& Bottom, float Y, float Half);
// Undercarriage frame, sprocket, idler, rollers of one crawler track.
void TrackFrame(FTerraMesh& M, FTerraMesh& D, const FTerraTrack& T, float Side);
void TrackShoe(FTerraMesh& M, const FTerraTrack& T);

void Axle(FTerraMesh& M, float X, float Z, float HalfWidth, float R); // beam with differential, along Y
void BuildDozer(FTerraVehicleModel& V);
void BuildLoader(FTerraVehicleModel& V);
void BuildExcavator(FTerraVehicleModel& V);
void BuildTruck(FTerraVehicleModel& V);
void BuildCompactor(FTerraVehicleModel& V);
void BuildBike(FTerraVehicleModel& V);
// TerraPartsBike.cpp: pieces that the actor places by itself.
constexpr float ChainStep = 0.03175f; // m, one piece of chain: two pitches
void ChainLink(FTerraMesh& M);
void Shock(FTerraMesh& Barrel, FTerraMesh& Rod, FTerraMesh& Eye);
void FreeHose(FTerraMesh& Barrel, FTerraMesh& Rod, FTerraMesh& Eye);
void FenderLip(FTerraMesh& M, const TArray<FVector3f>& Grid, int32 Columns); // rolled edge along the outer side of a Sheet
const TCHAR* Strokes(TCHAR C); // plain stroke letters on a grid 4 wide and 6 high
// Raised make name in plain stroke letters, on the side facing Side (+1 right, -1 left). Centre lies on the surface.
// Pitch (degrees, up towards +X) follows a sloping arm. Band = half length of a dark plate behind it, 0 for none.
void Name(FTerraMesh& M, const TCHAR* Text, const V3& Centre, float Side, float Height, float Pitch = 0.f, float Band = 0.f);
void BuildTrailer(FTerraVehicleModel& V);
}
