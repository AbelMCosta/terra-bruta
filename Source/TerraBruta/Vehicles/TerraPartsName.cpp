#include "Vehicles/TerraVehicleParts.h"

namespace TerraParts
{
// Strokes on a grid 4 wide and 6 high: pairs of digits x y, strokes separated by spaces.
static const TCHAR* Strokes(TCHAR C)
{
    switch (C)
    {
    case 'A': return TEXT("002640 1232");
    case 'B': return TEXT("00063645443303 3342413000");
    case 'C': return TEXT("4536160501103041");
    case 'D': return TEXT("00063645413000");
    case 'E': return TEXT("46060040 0333");
    case 'G': return TEXT("453616050110304143 2343");
    case 'H': return TEXT("0006 4046 0343");
    case 'I': return TEXT("2026");
    case 'J': return TEXT("4641301001");
    case 'K': return TEXT("0006 460340");
    case 'L': return TEXT("060040");
    case 'M': return TEXT("0006234640");
    case 'O': case '0': return TEXT("160501103041453616");
    case 'P': return TEXT("00063645443303");
    case 'R': return TEXT("00063645443303 2340");
    case 'S': return TEXT("453616050413334241301001");
    case 'T': return TEXT("0646 2026");
    case 'U': return TEXT("060110304146");
    case 'V': return TEXT("062046");
    case 'W': return TEXT("0610233046");
    case '1': return TEXT("152620");
    case '2': return TEXT("05163645440040");
    case '3': return TEXT("051636454433 1333 334241301001");
    case '4': return TEXT("36024232 3630");
    case '5': return TEXT("460603334241301001");
    case '8': return TEXT("163645443313040516 133342413010010213");
    case 0x00C1: return TEXT("002640 1232 2738");   // A acute
    case 0x00D4: return TEXT("160501103041453616 172837"); // O circumflex
    default: return TEXT("");
    }
}

void Name(FTerraMesh& M, const TCHAR* Text, const V3& Centre, float Side, float Height, float Pitch, float Band)
{
    const ETerraMat Old = M.Mat;
    const float U = Height / 6.f, Advance = 5.7f * U, Half = 0.55f * U, Out = FMath::Clamp(Height * 0.07f, 0.004f, 0.022f);
    const float Cs = FMath::Cos(FMath::DegreesToRadians(Pitch)), Sn = FMath::Sin(FMath::DegreesToRadians(Pitch));
    // Seen from outside, text runs forward on the right side and backward on the left side.
    const V3 Along = V3(Cs, 0.f, Sn) * Side, Up(-Sn, 0.f, Cs), Normal(0.f, Side, 0.f);
    V3 Base = Centre;
    if (Band > 0.f)
    {
        M.Mat = ETerraMat::Frame;
        const FTerraMesh::FScope S(M, Centre + Normal * 0.012f, FRotator3f(Pitch, 0.f, 0.f));
        M.Box(V3::ZeroVector, V3(Band, 0.016f, 0.76f * Height), 0.008f);
        Base += Normal * 0.027f;
    }
    M.Mat = ETerraMat::Accent;
    const int32 Len = FCString::Strlen(Text);
    for (int32 I = 0; I < Len; ++I)
    {
        const V3 Corner = Base + Along * ((float(I) - 0.5f * float(Len)) * Advance + 0.85f * U) - Up * (0.5f * Height);
        const TCHAR* P = Strokes(Text[I]);
        bool bPen = false;
        V3 Last = V3::ZeroVector;
        while (*P)
        {
            if (*P == ' ') { bPen = false; ++P; continue; }
            const V3 At = Corner + Along * (float(P[0] - '0') * U) + Up * (float(P[1] - '0') * U);
            P += 2;
            if (bPen)
            {
                const V3 D = At - Last;
                const FTerraMesh::FScope S(M, 0.5f * (At + Last), FRotationMatrix44f::MakeFromXY(D, V3(0.f, 1.f, 0.f)).Rotator());
                M.Box(V3::ZeroVector, V3(0.5f * D.Size() + Half * 0.55f, Out, Half), Out * 0.35f);
            }
            Last = At;
            bPen = true;
        }
    }
    M.Mat = Old;
}
}