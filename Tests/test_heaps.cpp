// Clay soaked through under a skin of mud and a machine that struggles in it: no pyramids. Wheel loader and truck built them
// 1.9 m high. Arguments: machine 0-4, way 0-3, seconds, m of mud.
#define main VehicleTests
#include "test_vehicle.cpp"
#undef main
int main(int, char** argv)
{
    const EVehicle kinds[] = {EVehicle::Dozer, EVehicle::WheelLoader, EVehicle::Compactor, EVehicle::ArticulatedTruck, EVehicle::Excavator};
    const int kind = std::atoi(argv[1]), way = std::atoi(argv[2]);
    const float seconds = float(std::atof(argv[3])), mud = float(std::atof(argv[4]));
    World w(48.f, 36.f);
    SoilLoad l; l.moisture = 1.f;
    l.volume[int(ESoil::Clay)] = 5.f;
    for (float x = 8.f; x < 42.f; x += 2.f) for (float y = 6.f; y < 32.f; y += 2.f) w.t->Deposit(w.At(x, y), 1.9f, l);
    w.Run(1.f);
    l = SoilLoad(); l.moisture = 1.f; l.volume[int(ESoil::Mud)] = 5.f * mud;
    if (mud > 0.f) for (float x = 8.f; x < 42.f; x += 2.f) for (float y = 6.f; y < 32.f; y += 2.f) w.t->Deposit(w.At(x, y), 1.9f, l);
    w.Run(2.f);
    const auto field = CreateGrainField(*w.t, 13333, 2);
    const auto step = [&] { field->Step(kFrame); };
    auto v = w.Make(kinds[kind], 25.f, 18.f);
    w.Run(1.f, step);
    std::vector<float> was;
    for (float x = 11.f; x < 39.f; x += 0.25f) for (float y = 9.f; y < 29.f; y += 0.25f) was.push_back(w.At(x, y).z);
    float most = 0.f, mostStep = 0.f;
    for (float t = 0.f; t < seconds; t += 4.f)
    {
        const int k = int(t / 4.f);
        VehicleInput in = Drive(way == 0 ? 0.f : (k & 1) ? -1.f : 1.f);
        if (way == 2) in.hydraulic[0] = (k & 1) ? 1.f : -1.f;
        if (way == 3) in.steer = (k / 2) & 1 ? 1.f : -1.f;
        v->SetInput(in);
        w.Run(4.f, step);
        float up = 0.f, steep = 0.f; Vec3 at; size_t n = 0;
        for (float x = 11.f; x < 39.f; x += 0.25f) for (float y = 9.f; y < 29.f; y += 0.25f)
        {
            const float z = w.At(x, y).z, rise = z - was[n++];
            if (rise > up) { up = rise; at = Vec3(x, y, z); }
            steep = std::max(steep, std::fabs(z - w.At(x + 0.25f, y).z));
        }
        most = std::max(most, up); mostStep = std::max(mostStep, steep);
        if (k % 10 == 9) { const Vec3 p = v->ModelTransform().pos; const TerrainSample s = w.t->Sample(w.At(at.x, at.y).x, w.At(at.x, at.y).y); std::printf("%4.0f s: up %.2f m at %.1f %.1f soil %d loose %.2f, step %.2f, machine %.1f %.1f %.2f slip %.2f\n", t + 4.f, up, at.x, at.y, int(s.soil), s.looseDepth, steep, p.x - w.At(0.f, 0.f).x, p.y - w.At(0.f, 0.f).y, p.z, v->Telemetry().slip); }
    }
    std::printf("most %.2f m, step %.2f\n", most, mostStep);
    // Turning on the spot with buried wheels leaves a rim round the machine: up to 0.75 m, then it grows no more.
    Check(most < (way == 3 ? 0.8f : 0.6f), "no pyramids");
    std::printf("%d failed\n", gFailed);
    return gFailed ? 1 : 0;
}
