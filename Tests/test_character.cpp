// Character controller tests on the real terrain and physics cores.
#include "Character/CharacterSim.h"

#include <cstdio>
#include <cstdlib>

using namespace terra;

static int Failures = 0;
static void Check(bool ok, const char* what, double value)
{
    std::printf("%s %-52s %.4f\n", ok ? "ok  " : "FAIL", what, value);
    if (!ok) ++Failures;
}

struct World
{
    std::unique_ptr<ITerrain> T;
    std::unique_ptr<IPhysics> P;
    std::unique_ptr<CharacterSim> C;
    float cx = 0.f, cy = 0.f, ground = 0.f;
    World()
    {
        TerrainConfig cfg;
        cfg.cellsX = cfg.cellsY = 193; // 48 m square
        cfg.flat = true;
        T = CreateTerrain(cfg);
        P = CreatePhysics(*T);
        C.reset(new CharacterSim(*P));
        cx = T->Origin().x + 24.f;
        cy = T->Origin().y + 24.f;
        ground = T->HeightAt(cx, cy);
    }
    void Place(float x, float y) { C->Teleport(Vec3(x, y, T->HeightAt(x, y) + 0.05f)); Run(1.f, CharInput()); }
    void Run(float seconds, const CharInput& in)
    {
        for (int i = 0, n = int(seconds * 60.f + 0.5f); i < n; ++i) { C->Step(1.f / 60.f, in); P->Tick(1.f / 60.f); }
    }
    // Plane rising along +X from x0 with the given angle, flat before it.
    void Ramp(float x0, float angle, float maxRise)
    {
        const float cell = T->CellSize();
        for (int y = 0; y < T->CellsY(); ++y)
            for (int x = 0; x < T->CellsX(); ++x)
            {
                const float wx = T->Origin().x + x * cell;
                const float wy = T->Origin().y + y * cell;
                const float rise = Clamp((wx - x0) * std::tan(angle), 0.f, maxRise);
                if (rise > 0.f) T->SetHeight(x, y, T->HeightAt(wx, wy) + rise);
            }
    }
};

static CharInput Forward(bool run = false)
{
    CharInput in;
    in.moveX = 1.f;
    in.run = run;
    return in;
}

static BodyDef BoxDef(const Vec3& pos, const Vec3& half)
{
    BodyDef d;
    d.flags = BodyKinematic;
    d.transform.pos = pos;
    Shape s;
    s.type = Shape::Box;
    s.halfExtents = half;
    d.shapes.push_back(s);
    return d;
}

int main()
{
    {
        World w;
        w.Place(w.cx - 8.f, w.cy);
        w.Run(0.5f, Forward());
        float x0 = w.C->State().pos.x;
        w.Run(3.f, Forward());
        const float walk = (w.C->State().pos.x - x0) / 3.f;
        Check(walk > 1.25f && walk < 1.75f, "walking speed m/s", walk);
        w.Run(0.5f, Forward(true));
        x0 = w.C->State().pos.x;
        w.Run(2.f, Forward(true));
        const float run = (w.C->State().pos.x - x0) / 2.f;
        Check(run > 3.7f && run < 4.9f, "running speed m/s", run);
        CharInput c = Forward();
        c.crouch = true;
        w.Run(0.5f, c);
        x0 = w.C->State().pos.x;
        w.Run(2.f, c);
        const float crouch = (w.C->State().pos.x - x0) / 2.f;
        Check(crouch > 0.6f && crouch < 1.0f, "crouch speed m/s", crouch);
        Check(w.C->State().height < 1.3f, "crouched height m", w.C->State().height);
    }
    {
        World w;
        w.Place(w.cx, w.cy);
        const float z0 = w.C->State().pos.z;
        float lo = z0, hi = z0;
        for (int i = 0; i < 300; ++i)
        {
            w.Run(1.f / 60.f, CharInput());
            lo = std::min(lo, w.C->State().pos.z);
            hi = std::max(hi, w.C->State().pos.z);
        }
        Check(std::fabs(z0 - w.T->HeightAt(w.cx, w.cy)) < 0.02f, "feet on the ground, error m", z0 - w.T->HeightAt(w.cx, w.cy));
        Check(hi - lo < 0.002f, "idle jitter over 5 s, m", hi - lo);
        CharInput j;
        j.jump = true;
        float apex = z0;
        for (int i = 0; i < 90; ++i) { w.Run(1.f / 60.f, j); apex = std::max(apex, w.C->State().pos.z); }
        Check(apex - z0 > 0.35f && apex - z0 < 0.65f, "jump height m", apex - z0);
        Check(w.C->State().mode == ECharMove::Ground && w.C->State().severity == 0.f, "jump lands softly, severity", w.C->State().severity);
        w.C->Teleport(Vec3(w.cx, w.cy, z0 + 6.f));
        w.Run(2.f, CharInput());
        Check(w.C->State().impact > 9.f && w.C->State().severity > 0.4f, "6 m fall impact m/s", w.C->State().impact);
    }
    {
        const float dry = CharacterSim::SlopeLimit(ESoil::Clay, 0.1f, 0.5f, 0.f);
        const float wet = CharacterSim::SlopeLimit(ESoil::Clay, 0.95f, 0.5f, 0.f);
        Check(wet < dry - 0.2f, "wet clay slope limit deg", wet * 57.3f);
        World w;
        w.Ramp(w.cx, 55.f / 57.3f, 6.f);
        w.Place(w.cx - 3.f, w.cy);
        float top = -1e9f;
        for (int i = 0; i < 360; ++i) { w.Run(1.f / 60.f, Forward(true)); top = std::max(top, w.C->State().pos.z); }
        Check(top - w.ground < 1.6f, "cannot run up 55 deg, best rise m", top - w.ground);
        const float x = w.cx + 2.f;
        w.C->Teleport(Vec3(x, w.cy, w.T->HeightAt(x, w.cy) + 0.02f));
        w.Run(0.5f, CharInput());
        Check(w.C->State().mode == ECharMove::Slide, "slides on 55 deg, mode", double(int(w.C->State().mode)));
        w.Run(2.f, CharInput());
        Check(w.C->State().pos.x < x - 0.8f, "slid downhill m", x - w.C->State().pos.x);
    }
    {
        World w;
        w.Ramp(w.cx, 25.f / 57.3f, 3.f);
        w.Place(w.cx - 2.f, w.cy);
        w.Run(5.f, Forward());
        Check(w.C->State().pos.z - w.ground > 1.5f, "walks up 25 deg, rise m", w.C->State().pos.z - w.ground);
    }
    {
        World w;
        const BodyDef d = BoxDef(Vec3(w.cx, w.cy, w.ground + 0.6f), Vec3(1.f, 1.f, 0.6f));
        const BodyId box = w.P->CreateBody(d);
        w.Place(w.cx - 1.8f, w.cy);
        w.Run(0.8f, Forward());
        Check(w.C->State().pos.z - w.ground < 0.2f, "box blocks walking, z m", w.C->State().pos.z - w.ground);
        CharInput j = Forward();
        j.jump = true;
        w.Run(0.2f, j);
        w.Run(1.2f, CharInput());
        Check(std::fabs(w.C->State().pos.z - w.ground - 1.2f) < 0.05f, "climbed 1.2 m box, z m", w.C->State().pos.z - w.ground);
        Check(w.C->State().groundBody == box, "standing on the box, body", double(w.C->State().groundBody));
        const float x0 = w.C->State().pos.x - w.cx;
        Transform t = d.transform;
        for (int i = 0; i < 240; ++i)
        {
            t.pos.x += 3.f / 60.f;
            w.P->SetTransform(box, t, false);
            w.P->SetVelocity(box, Vec3(3.f, 0.f, 0.f), Vec3());
            w.Run(1.f / 60.f, CharInput());
        }
        const float x1 = w.C->State().pos.x - t.pos.x;
        Check(std::fabs(x1 - x0) < 0.05f, "rides 12 m on a moving box, drift m", x1 - x0);
        Check(std::fabs(w.C->State().pos.z - w.ground - 1.2f) < 0.05f, "still on top, z m", w.C->State().pos.z - w.ground);
        w.P->DestroyBody(box);
        w.Run(2.f, CharInput());
        Check(std::fabs(w.C->State().pos.z - w.ground) < 0.05f, "box removed, back on ground, z m", w.C->State().pos.z - w.ground);
    }
    {
        World w;
        BodyDef d;
        d.mass = 20.f;
        d.inertia = Vec3(1.f, 1.f, 1.f);
        d.transform.pos = Vec3(w.cx, w.cy, w.ground + 0.3f);
        Shape s;
        s.type = Shape::Sphere;
        s.radius = 0.3f;
        d.shapes.push_back(s);
        const BodyId ball = w.P->CreateBody(d);
        w.Place(w.cx - 1.2f, w.cy);
        w.Run(2.5f, Forward());
        const float moved = w.P->GetState(ball).transform.pos.x - w.cx;
        Check(moved > 0.3f, "pushes a 20 kg ball, m", moved);
    }
    {
        World w;
        w.Place(w.cx, w.cy);
        const float cell = w.T->CellSize();
        for (int y = 0; y < w.T->CellsY(); ++y)
            for (int x = 0; x < w.T->CellsX(); ++x)
            {
                const float wx = w.T->Origin().x + x * cell, wy = w.T->Origin().y + y * cell;
                if (std::fabs(wx - w.cx) < 2.f && std::fabs(wy - w.cy) < 2.f) w.T->SetHeight(x, y, w.ground - 3.f);
            }
        w.Run(2.f, CharInput());
        Check(std::fabs(w.C->State().pos.z - w.T->HeightAt(w.cx, w.cy)) < 0.05f, "ground dug away 3 m, feet z m", w.C->State().pos.z - w.ground);
        Check(w.C->State().impact > 5.f, "and it counts as a fall, m/s", w.C->State().impact);
        // Deep water in the pit: swims and floats.
        // Poured in gently: a single dump sloshes for a long time.
        for (int i = 0; i < 400; ++i)
        {
            w.T->AddWater(Vec3(w.cx - 1.f + float(i % 3), w.cy - 1.f + float((i / 3) % 3), w.ground), 1.f, 0.1f);
            w.Run(0.05f, CharInput());
        }
        w.Run(20.f, CharInput());
        // Watch two seconds: the mode must not flicker even if the water surface does.
        int swimming = 0;
        double lo = 1e9, hi = -1e9;
        for (int i = 0; i < 120; ++i)
        {
            w.Run(1.f / 60.f, CharInput());
            swimming += w.C->State().mode == ECharMove::Swim ? 1 : 0;
            lo = std::min(lo, double(w.C->State().waterDepth));
            hi = std::max(hi, double(w.C->State().waterDepth));
        }
        Check(swimming == 120, "swims in deep water, frames of 120", swimming);
        Check(lo > 1.1 && hi < 1.7, "floats, lowest feet depth m", lo);
        std::printf("     highest feet depth %.3f\n", hi);
    }
    {
        World w;
        w.Place(w.cx, w.cy);
        const float before = w.T->Sample(w.cx + 3.f, w.cy).grass;
        w.Run(4.f, Forward());
        float minH = 1e9f;
        for (float dx = 0.5f; dx < 4.f; dx += 0.1f)
            for (float dy = -0.15f; dy <= 0.15f; dy += 0.05f) minH = std::min(minH, w.T->HeightAt(w.cx + dx, w.cy + dy));
        const float print = w.ground - minH;
        Check(w.C->State().steps > 5, "footfalls", double(w.C->State().steps));
        Check(print >= -0.001f && print < 0.05f, "footprint depth m (light)", print);
        std::printf("     grass before %.2f, after %.2f\n", before, w.T->Sample(w.cx + 3.f, w.cy).grass);
    }
    {
        World w;
        w.P->CreateBody(BoxDef(Vec3(w.cx + 2.f, w.cy, w.ground + 0.5f), Vec3(0.8f, 0.8f, 0.5f)));
        w.Place(w.cx, w.cy);
        std::srand(7);
        bool finite = true;
        CharInput in;
        for (int i = 0; i < 4000; ++i)
        {
            if (i % 20 == 0)
            {
                in.moveX = (std::rand() % 201 - 100) / 70.f;
                in.moveY = (std::rand() % 201 - 100) / 70.f;
                in.run = std::rand() % 2 == 0;
                in.crouch = std::rand() % 5 == 0;
                in.jump = std::rand() % 3 == 0;
            }
            CharInput f = in;
            if (i % 501 == 500) { f.moveX = std::nanf(""); f.moveY = INFINITY; }
            w.C->Step(i % 97 == 0 ? 0.4f : 1.f / 60.f, f);
            w.P->Tick(1.f / 60.f);
            const Vec3 p = w.C->State().pos, v = w.C->State().vel;
            finite = finite && std::isfinite(p.x + p.y + p.z + v.x + v.y + v.z) && p.z > w.ground - 1.f && p.z < w.ground + 6.f;
        }
        Check(finite, "4000 random steps, finite and in bounds", finite ? 1 : 0);
    }
    std::printf("%d failure(s)\n", Failures);
    return Failures ? 1 : 0;
}
