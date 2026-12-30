// The machine tables. Figures are typical of the size class, not of any real model.
#include "Vehicle/VehicleSpec.h"

namespace terra
{
namespace veh
{
namespace
{
constexpr float kRpm = 2.f * kPi / 60.f;

EngineSpec Diesel(float torque, float idleRpm, float ratedRpm, float inertia, float tank)
{
    EngineSpec e;
    e.maxTorque = torque;
    e.idle = idleRpm * kRpm;
    e.rated = ratedRpm * kRpm;
    e.limit = e.rated * 1.08f;
    e.inertia = inertia;
    e.tank = tank;
    return e;
}

// Both tracks: units 0 (left) and 1 (right), n flat segments each plus idler and sprocket.
void Tracks(Spec& s, float gauge, float length, float width, int n, float weight, float wheelR, float brake)
{
    s.tracked = true;
    for (int side = 0; side < 2; ++side)
    {
        UnitSpec u;
        u.radius = 1.f;
        u.inertia = 900.f;
        u.brake = brake;
        s.units.push_back(u);
        const float y = (side ? 0.5f : -0.5f) * gauge;
        for (int i = 0; i < n + 2; ++i)
        {
            ContactSpec c;
            c.unit = side;
            c.width = width;
            c.lug = 1.8f;
            if (i < n)
            {
                c.pos = {length * ((i + 0.5f) / n - 0.5f), y, 0.f};
                c.length = length;
                c.share = 1.f / n;
                c.load = weight / (2 * n);
                c.sag = 0.025f;
                c.bump = 0.05f;
                c.damping = 0.7f;
            }
            else
            {
                c.pos = {(i == n ? 0.5f : -0.5f) * (length + 0.35f), y, wheelR + 0.05f};
                c.radius = wheelR;
                c.length = 0.35f;
                c.load = weight * 0.15f;
                c.sag = 0.03f;
                c.gap = true;
                c.damping = 0.6f;
            }
            s.contacts.push_back(c);
        }
    }
}

// Left and right wheel of an axle; each wheel is its own unit.
void Axle(Spec& s, int body, float x, float track, float radius, float width, float load, float sag,
          float bump, float lug, float inertia, float brake, bool driven = true, bool oscillating = false)
{
    for (int side = 0; side < 2; ++side)
    {
        UnitSpec u;
        u.radius = radius;
        u.inertia = inertia;
        u.driven = driven;
        u.brake = brake;
        ContactSpec c;
        c.body = body;
        c.unit = int(s.units.size());
        c.pos = {x, (side ? 0.5f : -0.5f) * track, radius};
        c.radius = radius;
        c.width = width;
        c.length = 0.5f * radius;
        c.lug = lug;
        c.load = load;
        c.sag = sag;
        c.bump = bump;
        c.oscillating = oscillating;
        s.units.push_back(u);
        s.contacts.push_back(c);
    }
}

void Hull(Spec& s, int body, float x0, float x1, float y, float z0, float z1)
{
    for (float x : {x0, x1})
        for (float yy : {-y, y})
        {
            s.hull[body].push_back({x, yy, z0});
            if (z1 != z0) s.hull[body].push_back({x, yy, z1});
        }
}

void SetJoint(ToolSpec& t, int i, float lo, float hi, float start, float rate, float torque)
{
    t.lo[i] = lo;
    t.hi[i] = hi;
    t.start[i] = start;
    t.rate[i] = rate;
    t.torque[i] = torque;
}

// ---- 20 t crawler dozer, 3.2 m semi-U blade ----
// Half as much engine again as the real class has (150 kW): with the real figure it crawled in first gear in every deep
// cut, which felt weak to play.
Spec Dozer()
{
    Spec s;
    s.type = EVehicle::Dozer;
    s.body[0] = {20000.f, {0.1f, 0.f, 0.95f}, {4.6f, 2.5f, 1.9f}};
    s.engine = Diesel(1235.f, 750.f, 2000.f, 4.f, 440.f);
    s.gears = {215.f, 122.f, 68.f};      // 3.6 / 6.2 / 11 km/h
    s.reverse = 95.f;                    // 8 km/h
    s.stall = 165.f;
    s.maxSpeed = 3.05f;
    s.steerForce = 170000.f;
    s.coastBrake = 0.25f;
    Tracks(s, 1.95f, 3.0f, 0.6f, 6, 20000.f * kGravity, 0.4f, 140000.f);
    s.lumps = {{0, 16800.f, {-0.25f, 0.f, 1.0f}}, {0, 700.f, {-2.6f, 0.f, 0.8f}}};
    s.boxes = {{0, {-0.35f, 0.f, 1.25f}, {1.65f, 0.6f, 0.55f}}, {0, {-0.7f, 0.f, 2.3f}, {0.75f, 0.75f, 0.65f}},
               {0, {0.f, -0.98f, 0.5f}, {1.75f, 0.3f, 0.45f}}, {0, {0.f, 0.98f, 0.5f}, {1.75f, 0.3f, 0.45f}}};
    Hull(s, 0, -1.4f, 1.4f, 0.4f, 0.4f, 0.4f);
    Hull(s, 0, -1.4f, 0.f, 0.75f, 2.95f, 2.95f);
    Hull(s, 0, -1.7f, 1.7f, 1.28f, 0.95f, 0.95f);
    // 0 blade lift (rad of the push arms), 1 tilt, 2 pitch, 3 ripper depth (m).
    ToolSpec& t = s.tool;
    t.width = 3.2f; t.faceHeight = 1.3f; t.capacity = 4.6f; t.rake = 1.0f; t.downForce = 90000.f;
    t.pivot = {-0.15f, 0.f, 0.55f};
    t.edge = {2.95f, 0.f, -0.55f};
    SetJoint(t, 0, -0.17f, 0.36f, 0.10f, 0.16f, 180000.f);
    SetJoint(t, 1, -0.17f, 0.17f, 0.f, 0.12f, 120000.f);
    SetJoint(t, 2, -0.18f, 0.18f, 0.f, 0.15f, 120000.f);
    SetJoint(t, 3, -0.45f, 0.6f, -0.45f, 0.35f, 130000.f);
    t.power = 60000.f;
    s.seat = {-0.75f, 0.f, 1.95f}; s.exit = {-0.7f, -2.1f, 0.f}; s.hitch = {-3.1f, 0.f, 0.75f};
    return s;
}

// ---- 19 t articulated wheel loader, 170 kW, 3 m3 bucket ----
Spec Loader()
{
    Spec s;
    s.type = EVehicle::WheelLoader;
    s.articulated = true;
    s.body[0] = {11500.f, {-1.6f, 0.f, 1.25f}, {3.4f, 2.3f, 1.8f}};
    s.body[1] = {7500.f, {1.65f, 0.f, 1.05f}, {3.0f, 2.3f, 1.4f}};
    s.engine = Diesel(1080.f, 750.f, 2100.f, 3.5f, 290.f);
    s.gears = {92.f, 48.f, 28.f, 16.f};  // 6.8 / 13 / 22 / 39 km/h
    s.reverse = 48.f;
    s.stall = 170.f;
    s.maxSpeed = 10.8f;
    s.steerForce = 14000.f;
    s.shaftLock = 90000.f;               // four-wheel drive without a centre differential
    s.coastBrake = 0.05f;
    s.dragArea = 6.f;
    s.artMax = 0.68f; s.artRate = 0.42f; s.artTorque = 170000.f;
    s.hinge = {0.f, 0.f, 1.0f};
    Axle(s, 1, 1.65f, 2.1f, 0.875f, 0.60f, 39000.f, 0.055f, 0.13f, 1.4f, 110.f, 16000.f);
    Axle(s, 0, -1.65f, 2.1f, 0.875f, 0.60f, 54000.f, 0.065f, 0.13f, 1.4f, 110.f, 16000.f, true, true);
    s.lumps = {{0, 11500.f, {-1.6f, 0.f, 1.25f}}, {1, 4500.f, {1.2f, 0.f, 0.95f}}};
    s.boxes = {{0, {-1.95f, 0.f, 1.55f}, {1.35f, 0.75f, 0.6f}}, {0, {-0.45f, 0.f, 2.45f}, {0.7f, 0.75f, 0.85f}},
               {0, {-1.65f, 0.f, 0.8f}, {0.75f, 1.3f, 0.7f}}, {1, {1.0f, 0.f, 1.45f}, {0.6f, 0.6f, 0.75f}},
               {1, {1.65f, 0.f, 0.8f}, {0.75f, 1.3f, 0.7f}}};
    Hull(s, 0, -3.2f, -0.4f, 0.7f, 0.5f, 0.5f);
    Hull(s, 0, -1.1f, 0.2f, 0.75f, 3.25f, 3.25f);
    Hull(s, 1, 0.5f, 1.8f, 0.5f, 0.45f, 2.2f);
    // 0 arm angle, 1 bucket angle (from the frame: the linkage keeps the bucket level while lifting).
    ToolSpec& t = s.tool;
    t.body = 1;
    t.width = 2.75f; t.faceHeight = 1.15f; t.capacity = 3.0f; t.rake = 0.5f; t.downForce = 90000.f;
    t.pivot = {0.75f, 0.f, 2.15f};
    t.len1 = 2.77f;
    t.edge = {1.25f, 0.f, -0.25f};
    SetJoint(t, 0, -0.82f, 0.76f, -0.68f, 0.30f, 190000.f);
    SetJoint(t, 1, -0.88f, 0.80f, 0.45f, 0.85f, 170000.f);
    t.power = 75000.f;
    s.seat = {-0.45f, 0.f, 2.05f}; s.exit = {-0.5f, -2.2f, 0.f}; s.hitch = {-3.45f, 0.f, 0.75f};
    return s;
}

// ---- 22 t hydraulic excavator, 122 kW, 1.1 m3 bucket ----
Spec Excavator()
{
    Spec s;
    s.type = EVehicle::Excavator;
    s.body[0] = {22000.f, {0.f, 0.f, 1.05f}, {6.5f, 2.9f, 2.0f}};
    s.engine = Diesel(720.f, 850.f, 1800.f, 3.f, 400.f);
    s.trans = ETrans::Hydrostatic;
    s.maxSpeed = 1.55f;                  // 5.6 km/h
    s.driveForce = 105000.f;
    s.coastBrake = 1.f;
    Tracks(s, 2.38f, 3.6f, 0.6f, 6, 22000.f * kGravity, 0.4f, 140000.f);
    s.lumps = {{0, 8300.f, {0.f, 0.f, 0.5f}}};
    s.boxes = {{0, {0.f, -1.19f, 0.45f}, {2.1f, 0.3f, 0.42f}}, {0, {0.f, 1.19f, 0.45f}, {2.1f, 0.3f, 0.42f}},
               {0, {0.f, 0.f, 0.65f}, {1.0f, 0.9f, 0.25f}}};
    Hull(s, 0, -1.6f, 1.6f, 0.6f, 0.42f, 0.42f);
    Hull(s, 0, -2.0f, 2.0f, 1.45f, 0.9f, 0.9f);
    Hull(s, 0, -1.6f, 1.2f, 1.2f, 2.9f, 2.9f);
    // 0 boom angle, 1 stick relative to boom, 2 bucket relative to stick, 3 swing.
    ToolSpec& t = s.tool;
    t.width = 1.2f; t.faceHeight = 1.0f; t.capacity = 1.1f; t.rake = 0.8f; t.downForce = 90000.f;
    t.pivot = {0.35f, 0.f, 1.75f};       // in the house, before swinging
    t.len1 = 5.7f; t.len2 = 2.9f; t.len3 = 1.45f;
    SetJoint(t, 0, -0.75f, 1.05f, 0.75f, 0.34f, 950000.f);
    SetJoint(t, 1, -2.65f, -0.62f, -2.1f, 0.55f, 500000.f);
    SetJoint(t, 2, -2.35f, 0.5f, -1.4f, 1.05f, 230000.f);
    SetJoint(t, 3, -1e9f, 1e9f, 0.f, 1.1f, 80000.f); // slewing ring: no stops
    t.power = 105000.f;
    s.seat = {0.55f, -0.86f, 1.75f}; s.exit = {0.4f, -2.4f, 0.f}; s.hitch = {-1.9f, 0.f, 0.75f};
    return s;
}

// ---- 6x6 articulated dump truck, 29.5 t empty, 28 t payload, 265 kW ----
Spec Truck()
{
    Spec s;
    s.type = EVehicle::ArticulatedTruck;
    s.articulated = true;
    s.body[0] = {15000.f, {2.8f, 0.f, 1.3f}, {4.2f, 2.8f, 1.9f}};
    s.body[1] = {14500.f, {-1.75f, 0.f, 1.25f}, {5.2f, 2.8f, 1.5f}};
    s.engine = Diesel(1860.f, 700.f, 2000.f, 5.f, 380.f);
    s.gears = {73.f, 49.f, 34.f, 23.2f, 16.f, 11.25f}; // 8 .. 55 km/h
    s.reverse = 62.5f;
    s.stall = 165.f;
    s.maxSpeed = 15.3f;
    s.steerForce = 60000.f;              // all differentials lock when a wheel spins
    s.shaftLock = 120000.f;
    s.coastBrake = 0.03f;
    s.dragArea = 7.f;
    s.artMax = 0.75f; s.artRate = 0.40f; s.artTorque = 260000.f; s.artSign = -1.f;
    s.hinge = {1.2f, 0.f, 1.0f};
    // Wide low-pressure tyres (750/65 R25 class) of 1.66 m, 4.2 m from the front axle to the bogie, 1.67 m between the rear axles.
    Axle(s, 0, 2.9f, 2.25f, 0.83f, 0.72f, 76000.f, 0.08f, 0.20f, 1.35f, 130.f, 17000.f);
    Axle(s, 1, -1.3f, 2.25f, 0.83f, 0.72f, 34500.f, 0.045f, 0.22f, 1.35f, 130.f, 17000.f);
    Axle(s, 1, -2.97f, 2.25f, 0.83f, 0.72f, 34500.f, 0.045f, 0.22f, 1.35f, 130.f, 17000.f);
    s.lumps = {{0, 15000.f, {2.8f, 0.f, 1.3f}}, {1, 9500.f, {-1.65f, 0.f, 0.95f}}};
    s.boxes = {{0, {4.15f, 0.f, 1.65f}, {1.2f, 0.95f, 0.5f}}, {0, {2.2f, 0.f, 2.45f}, {0.72f, 1.0f, 0.98f}}, {0, {5.0f, 0.f, 0.9f}, {0.45f, 1.4f, 0.22f}},
               {0, {2.9f, 0.f, 0.83f}, {0.78f, 1.47f, 0.72f}}, {1, {-1.85f, 0.f, 0.95f}, {2.3f, 0.5f, 0.27f}},
               {1, {-2.135f, 0.f, 0.83f}, {1.6f, 1.47f, 0.72f}}};
    Hull(s, 0, 3.9f, 5.35f, 1.1f, 0.62f, 2.1f);
    Hull(s, 0, 1.5f, 2.7f, 1.0f, 3.4f, 3.4f);
    Hull(s, 1, -4.1f, 0.4f, 0.5f, 0.6f, 0.6f);
    Hull(s, 1, -4.6f, 0.55f, 1.45f, 2.95f, 2.95f);
    // 0 bed angle. The bed hinge is at the back of the rear frame.
    ToolSpec& t = s.tool;
    t.body = 1;
    t.width = 2.7f; t.capacity = 17.f;
    t.pivot = {-3.75f, 0.f, 1.30f};
    SetJoint(t, 0, 0.f, 1.22f, 0.f, 0.11f, 1.2e6f);
    t.power = 90000.f;
    for (ContactSpec& c : s.contacts) c.length = 0.60f; // they flatten over a longer patch than a hard tyre
    // Walking beams join the rear wheels of each side; the front half can roll in the joint, felt here as a swinging front axle.
    const auto beam = [&](int a, int b, float swing) { s.contacts[size_t(a)].beam = b; s.contacts[size_t(b)].beam = a; s.contacts[size_t(a)].swing = s.contacts[size_t(b)].swing = swing; };
    beam(2, 4, 0.17f);
    beam(3, 5, 0.17f);
    beam(0, 1, 0.17f);
    // The drawn body is a V of the same cross-section area as this box (TerraTruckFill in the Unreal module).
    s.bed[0] = -4.6f; s.bed[1] = -1.45f; s.bed[2] = 1.40f; s.bed[3] = 0.55f; s.bed[4] = 1.45f; s.bed[5] = 2.82f;
    s.seat = {2.12f, 0.f, 2.14f}; s.exit = {1.66f, -2.3f, 0.f}; s.hitch = {-4.4f, 0.f, 0.75f}; s.hitchBody = 1;
    return s;
}

// ---- 12 t single drum vibratory roller, 97 kW ----
Spec Compactor()
{
    Spec s;
    s.type = EVehicle::Compactor;
    s.articulated = true;
    s.body[0] = {6300.f, {-1.45f, 0.f, 1.15f}, {2.6f, 2.1f, 1.6f}};
    s.body[1] = {5700.f, {1.5f, 0.f, 0.8f}, {1.9f, 2.2f, 1.4f}};
    s.engine = Diesel(520.f, 800.f, 2200.f, 2.f, 250.f);
    s.gears = {105.f, 54.f};             // 6 / 12 km/h
    s.reverse = 80.f;
    s.stall = 175.f;
    s.maxSpeed = 3.3f;
    s.steerForce = 9000.f;
    s.shaftLock = 25000.f;               // hydrostatic drive keeps drum and wheels at the same pace
    s.coastBrake = 0.35f;
    s.artMax = 0.6f; s.artRate = 0.35f; s.artTorque = 90000.f;
    s.hinge = {0.f, 0.f, 0.75f};
    Axle(s, 0, -1.45f, 1.62f, 0.75f, 0.55f, 30500.f, 0.05f, 0.12f, 1.35f, 80.f, 9000.f);
    UnitSpec drum;
    drum.radius = 0.75f;
    drum.inertia = 1100.f;
    drum.brake = 9000.f;
    s.units.push_back(drum);
    for (float y : {-0.7f, 0.f, 0.7f})
    {
        ContactSpec c;
        c.body = 1;
        c.unit = 2;
        c.pos = {1.5f, y, 0.75f};
        c.radius = 0.75f;
        c.width = 0.7f;
        c.length = 0.25f;
        c.lug = 0.8f;
        c.load = 18600.f;
        c.sag = 0.02f;
        c.bump = 0.05f;
        c.damping = 0.5f;
        s.contacts.push_back(c);
    }
    s.lumps = {{0, 6300.f, {-1.45f, 0.f, 1.15f}}, {1, 5700.f, {1.5f, 0.f, 0.8f}}};
    s.boxes = {{0, {-1.75f, 0.f, 1.35f}, {0.95f, 0.65f, 0.5f}}, {0, {-0.5f, 0.f, 2.1f}, {0.6f, 0.75f, 0.85f}},
               {0, {-1.45f, 0.f, 0.75f}, {0.7f, 1.05f, 0.65f}}, {1, {1.5f, 0.f, 0.75f}, {0.72f, 1.1f, 0.68f}}};
    Hull(s, 0, -2.7f, -0.3f, 0.7f, 0.5f, 0.5f);
    Hull(s, 0, -1.1f, 0.1f, 0.75f, 2.95f, 2.95f);
    Hull(s, 1, 0.75f, 2.3f, 1.15f, 0.85f, 0.85f);
    s.tool.power = 30000.f;              // vibration
    s.seat = {-0.55f, 0.f, 1.7f}; s.exit = {-0.5f, -1.9f, 0.f}; s.hitch = {-2.85f, 0.f, 0.75f};
    return s;
}

// ---- 450 cc motocross bike, 110 kg + 80 kg rider ----
Spec Bike()
{
    Spec s;
    s.type = EVehicle::DirtBike;
    s.body[0] = {190.f, {-0.03f, 0.f, 0.80f}, {1.45f, 0.55f, 1.05f}};
    s.engine.maxTorque = 48.f;
    s.engine.idle = 1900.f * kRpm;
    s.engine.rated = 9500.f * kRpm;
    s.engine.limit = 10800.f * kRpm;
    s.engine.inertia = 0.018f;
    s.engine.tank = 7.5f;
    const float c[5] = {0.55f, 0.82f, 0.97f, 1.f, 0.80f};
    for (int i = 0; i < 5; ++i) s.engine.curve[i] = c[i];
    s.trans = ETrans::Clutch;
    s.gears = {24.f, 17.5f, 13.6f, 11.2f, 9.4f}; // 50 .. 128 km/h at rated speed
    s.reverse = 60.f;                    // walked backwards
    s.maxSpeed = 36.f;
    s.dragArea = 0.55f;
    for (int i = 0; i < 2; ++i)
    {
        UnitSpec u;
        u.radius = i ? 0.34f : 0.35f;
        u.inertia = i ? 0.65f : 0.5f;
        u.driven = i == 1;
        u.brake = i ? 420.f : 620.f;
        u.hand = i == 1;
        s.units.push_back(u);
        ContactSpec k;
        k.unit = i;
        k.pos = {i ? -0.74f : 0.74f, 0.f, u.radius};
        k.radius = u.radius;
        k.width = i ? 0.11f : 0.09f;
        k.length = 0.16f;
        k.lug = 1.7f;
        k.knobs = 0.5f;
        k.load = 930.f;
        k.sag = 0.09f;
        k.bump = 0.21f;
        k.damping = 0.42f;
        k.steered = i == 0;
        s.contacts.push_back(k);
    }
    s.lumps = {{0, 190.f, {-0.03f, 0.f, 0.80f}}};
    s.boxes = {{0, {0.f, 0.f, 0.62f}, {0.55f, 0.13f, 0.28f}}, {0, {-0.1f, 0.f, 1.25f}, {0.25f, 0.2f, 0.4f}}};
    s.hull[0] = {{0.f, 0.f, 0.30f}, {0.55f, -0.42f, 1.10f}, {0.55f, 0.42f, 1.10f}, {-0.1f, -0.25f, 0.34f},
                 {-0.1f, 0.25f, 0.34f}, {-0.1f, 0.f, 1.65f}, {-0.9f, 0.f, 0.95f}};
    s.seat = {-0.27f, 0.f, 0.96f}; s.exit = {-0.1f, -0.8f, 0.f}; s.hitch = {-0.75f, 0.f, 0.5f};
    return s;
}

// ---- Tandem tipping trailer, 2.2 t empty, 8 t payload ----
Spec Trailer()
{
    Spec s;
    s.type = EVehicle::Trailer;
    s.body[0] = {2200.f, {-0.55f, 0.f, 0.85f}, {4.2f, 2.2f, 1.0f}};
    s.trans = ETrans::None;
    Axle(s, 0, -0.35f, 2.0f, 0.5f, 0.38f, 5400.f, 0.035f, 0.18f, 1.1f, 14.f, 7000.f, false);
    Axle(s, 0, -1.45f, 2.0f, 0.5f, 0.38f, 5400.f, 0.035f, 0.18f, 1.1f, 14.f, 7000.f, false);
    s.lumps = {{0, 1500.f, {-0.35f, 0.f, 0.75f}}};
    s.boxes = {{0, {-0.9f, 0.f, 0.75f}, {2.0f, 0.75f, 0.15f}}, {0, {2.0f, 0.f, 0.72f}, {0.9f, 0.2f, 0.08f}}};
    Hull(s, 0, -2.9f, 1.1f, 1.1f, 0.6f, 1.75f);
    ToolSpec& t = s.tool;
    t.width = 2.1f; t.capacity = 5.5f;
    t.pivot = {-2.75f, 0.f, 0.95f};
    SetJoint(t, 0, 0.f, 0.95f, 0.f, 0.12f, 1.5e5f);
    s.bed[0] = -2.9f; s.bed[1] = -1.05f; s.bed[2] = 0.98f; s.bed[3] = 1.05f; s.bed[4] = 1.05f; s.bed[5] = 1.8f;
    s.seat = {0.f, 0.f, 1.2f}; s.exit = {0.f, -1.8f, 0.f}; s.hitch = {2.95f, 0.f, 0.75f}; // tongue
    return s;
}
} // namespace

const Spec& GetSpec(EVehicle type)
{
    static const Spec all[] = {Dozer(), Loader(), Excavator(), Truck(), Compactor(), Bike(), Trailer()};
    const int i = static_cast<int>(type);
    return all[i < static_cast<int>(EVehicle::Count) ? i : 0];
}
} // namespace veh
} // namespace terra
