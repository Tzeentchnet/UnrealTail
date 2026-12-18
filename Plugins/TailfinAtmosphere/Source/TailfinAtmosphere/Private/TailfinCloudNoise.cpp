#include "TailfinCloudNoise.h"

namespace
{
	struct FMulberry32
	{
		uint32 State;
		explicit FMulberry32(uint32 Seed) : State(Seed) {}

		float Next()
		{
			State += 0x6D2B79F5u;
			uint32 T = (State ^ (State >> 15)) * (1u | State);
			T = (T + ((T ^ (T >> 7)) * (61u | T))) ^ T;
			return static_cast<float>(static_cast<double>(T ^ (T >> 14)) / 4294967296.0);
		}
	};

	TArray<float> BuildWorleyPoints3D(int32 Period, uint32 Seed)
	{
		FMulberry32 Rng(Seed);
		const int32 Total = Period * Period * Period;
		TArray<float> Pts;
		Pts.SetNumUninitialized(Total * 3);
		for (int32 i = 0; i < Total; ++i)
		{
			Pts[i * 3 + 0] = Rng.Next();
			Pts[i * 3 + 1] = Rng.Next();
			Pts[i * 3 + 2] = Rng.Next();
		}
		return Pts;
	}

	TArray<float> SamplePeriodicWorley3DGrid(int32 Size, int32 Period, const TArray<float>& Pts)
	{
		TArray<float> Out;
		Out.SetNumUninitialized(Size * Size * Size);
		const float InvSize = static_cast<float>(Period) / static_cast<float>(Size);
		const int32 P2 = Period * Period;

		for (int32 z = 0; z < Size; ++z)
		{
			const float Fz = z * InvSize;
			const int32 Cz = FMath::FloorToInt(Fz);
			const float Lz = Fz - Cz;
			const int32 ZOff = z * Size * Size;
			const int32 Nz[3] = { (Cz - 1 + Period) % Period, Cz % Period, (Cz + 1) % Period };

			for (int32 y = 0; y < Size; ++y)
			{
				const float Fy = y * InvSize;
				const int32 Cy = FMath::FloorToInt(Fy);
				const float Ly = Fy - Cy;
				const int32 YZOff = ZOff + y * Size;
				const int32 Ny[3] = { (Cy - 1 + Period) % Period, Cy % Period, (Cy + 1) % Period };

				for (int32 x = 0; x < Size; ++x)
				{
					const float Fx = x * InvSize;
					const int32 Cx = FMath::FloorToInt(Fx);
					const float Lx = Fx - Cx;
					const int32 Nx[3] = { (Cx - 1 + Period) % Period, Cx % Period, (Cx + 1) % Period };

					float MinDistSq = 10.0f;
					for (int32 iz = 0; iz < 3; ++iz)
					{
						const float Dz = static_cast<float>(iz - 1);
						const int32 NzBase = Nz[iz] * P2;
						for (int32 iy = 0; iy < 3; ++iy)
						{
							const float Dy = static_cast<float>(iy - 1);
							const int32 NyzBase = NzBase + Ny[iy] * Period;
							for (int32 ix = 0; ix < 3; ++ix)
							{
								const float Dx = static_cast<float>(ix - 1);
								const int32 Idx = (NyzBase + Nx[ix]) * 3;
								const float Ox = Dx + Pts[Idx] - Lx;
								const float Oy = Dy + Pts[Idx + 1] - Ly;
								const float Oz = Dz + Pts[Idx + 2] - Lz;
								const float DSq = Ox * Ox + Oy * Oy + Oz * Oz;
								if (DSq < MinDistSq) MinDistSq = DSq;
							}
						}
					}

					const float Dist = FMath::Sqrt(MinDistSq);
					const float Inv = 1.0f - FMath::Min(1.0f, Dist * 1.04f);
					Out[YZOff + x] = Inv * Inv * (3.0f - 2.0f * Inv);
				}
			}
		}
		return Out;
	}

	FORCEINLINE float Wrap01(float X)
	{
		return X - FMath::FloorToFloat(X);
	}

	float SamplePeriodicValue3D(float X, float Y, float Z, int32 Period, const TArray<float>& Grid)
	{
		const float Fx = Wrap01(X) * Period;
		const float Fy = Wrap01(Y) * Period;
		const float Fz = Wrap01(Z) * Period;

		const int32 X0 = FMath::FloorToInt(Fx) % Period;
		const int32 Y0 = FMath::FloorToInt(Fy) % Period;
		const int32 Z0 = FMath::FloorToInt(Fz) % Period;
		const int32 X1 = (X0 + 1) % Period;
		const int32 Y1 = (Y0 + 1) % Period;
		const int32 Z1 = (Z0 + 1) % Period;

		const float Tx = Fx - FMath::FloorToFloat(Fx);
		const float Ty = Fy - FMath::FloorToFloat(Fy);
		const float Tz = Fz - FMath::FloorToFloat(Fz);
		const float Sx = Tx * Tx * (3.0f - 2.0f * Tx);
		const float Sy = Ty * Ty * (3.0f - 2.0f * Ty);
		const float Sz = Tz * Tz * (3.0f - 2.0f * Tz);

		const int32 P2 = Period * Period;
		const float C000 = Grid[Z0 * P2 + Y0 * Period + X0];
		const float C100 = Grid[Z0 * P2 + Y0 * Period + X1];
		const float C010 = Grid[Z0 * P2 + Y1 * Period + X0];
		const float C110 = Grid[Z0 * P2 + Y1 * Period + X1];
		const float C001 = Grid[Z1 * P2 + Y0 * Period + X0];
		const float C101 = Grid[Z1 * P2 + Y0 * Period + X1];
		const float C011 = Grid[Z1 * P2 + Y1 * Period + X0];
		const float C111 = Grid[Z1 * P2 + Y1 * Period + X1];

		const float C00 = C000 + (C100 - C000) * Sx;
		const float C10 = C010 + (C110 - C010) * Sx;
		const float C01 = C001 + (C101 - C001) * Sx;
		const float C11 = C011 + (C111 - C011) * Sx;
		const float C0 = C00 + (C10 - C00) * Sy;
		const float C1 = C01 + (C11 - C01) * Sy;
		return C0 + (C1 - C0) * Sz;
	}

	float TrilinearSample3D(const TArray<float>& Field, int32 Size, float U, float V, float W)
	{
		const float Fx = Wrap01(U) * Size;
		const float Fy = Wrap01(V) * Size;
		const float Fz = Wrap01(W) * Size;
		const int32 X0 = FMath::FloorToInt(Fx) % Size;
		const int32 Y0 = FMath::FloorToInt(Fy) % Size;
		const int32 Z0 = FMath::FloorToInt(Fz) % Size;
		const int32 X1 = (X0 + 1) % Size;
		const int32 Y1 = (Y0 + 1) % Size;
		const int32 Z1 = (Z0 + 1) % Size;
		const float Tx = Fx - FMath::FloorToFloat(Fx);
		const float Ty = Fy - FMath::FloorToFloat(Fy);
		const float Tz = Fz - FMath::FloorToFloat(Fz);

		const int32 S2 = Size * Size;
		const float C000 = Field[Z0 * S2 + Y0 * Size + X0];
		const float C100 = Field[Z0 * S2 + Y0 * Size + X1];
		const float C010 = Field[Z0 * S2 + Y1 * Size + X0];
		const float C110 = Field[Z0 * S2 + Y1 * Size + X1];
		const float C001 = Field[Z1 * S2 + Y0 * Size + X0];
		const float C101 = Field[Z1 * S2 + Y0 * Size + X1];
		const float C011 = Field[Z1 * S2 + Y1 * Size + X0];
		const float C111 = Field[Z1 * S2 + Y1 * Size + X1];

		const float C00 = C000 + (C100 - C000) * Tx;
		const float C10 = C010 + (C110 - C010) * Tx;
		const float C01 = C001 + (C101 - C001) * Tx;
		const float C11 = C011 + (C111 - C011) * Tx;
		const float C0 = C00 + (C10 - C00) * Ty;
		const float C1 = C01 + (C11 - C01) * Ty;
		return C0 + (C1 - C0) * Tz;
	}

	float SamplePeriodicValue2D(float U, float V, int32 Period, const TArray<float>& Grid)
	{
		const float Fx = Wrap01(U) * Period;
		const float Fy = Wrap01(V) * Period;
		const int32 X0 = FMath::FloorToInt(Fx) % Period;
		const int32 Y0 = FMath::FloorToInt(Fy) % Period;
		const int32 X1 = (X0 + 1) % Period;
		const int32 Y1 = (Y0 + 1) % Period;
		const float Tx = Fx - FMath::FloorToFloat(Fx);
		const float Ty = Fy - FMath::FloorToFloat(Fy);
		const float Sx = Tx * Tx * (3.0f - 2.0f * Tx);
		const float Sy = Ty * Ty * (3.0f - 2.0f * Ty);

		const float C00 = Grid[Y0 * Period + X0];
		const float C10 = Grid[Y0 * Period + X1];
		const float C01 = Grid[Y1 * Period + X0];
		const float C11 = Grid[Y1 * Period + X1];
		const float C0 = C00 + (C10 - C00) * Sx;
		const float C1 = C01 + (C11 - C01) * Sx;
		return C0 + (C1 - C0) * Sy;
	}

	TArray<float> BuildPeriodicGrid2D(int32 Period, uint32 Seed)
	{
		FMulberry32 Rng(Seed);
		TArray<float> Grid;
		Grid.SetNumUninitialized(Period * Period);
		for (int32 i = 0; i < Grid.Num(); ++i)
		{
			Grid[i] = Rng.Next();
		}
		return Grid;
	}

	FORCEINLINE int32 PosMod(int32 A, int32 M)
	{
		const int32 R = A % M;
		return R < 0 ? R + M : R;
	}

	FVector4f SamplePeriodicRgba2D(const TArray<uint8>& Bytes, int32 Size, float U, float V)
	{
		const float Px = Wrap01(U) * Size - 0.5f;
		const float Py = Wrap01(V) * Size - 0.5f;
		const int32 X0 = FMath::FloorToInt(Px);
		const int32 Y0 = FMath::FloorToInt(Py);
		const float Tx = Px - X0;
		const float Ty = Py - Y0;

		FVector4f Sum(0.0f, 0.0f, 0.0f, 0.0f);
		for (int32 dy = 0; dy < 2; ++dy)
		{
			const int32 Row = PosMod(Y0 + dy, Size) * Size;
			const float Wy = (dy ? Ty : (1.0f - Ty));
			for (int32 dx = 0; dx < 2; ++dx)
			{
				const int32 Idx = (Row + PosMod(X0 + dx, Size)) * 4;
				const float W = (dx ? Tx : (1.0f - Tx)) * Wy / 255.0f;
				Sum.X += Bytes[Idx + 0] * W;
				Sum.Y += Bytes[Idx + 1] * W;
				Sum.Z += Bytes[Idx + 2] * W;
				Sum.W += Bytes[Idx + 3] * W;
			}
		}
		return Sum;
	}

	FVector4f SamplePeriodicRgba3D(const TArray<uint8>& Bytes, int32 Size, float U, float V, float W)
	{
		const float Px = Wrap01(U) * Size - 0.5f;
		const float Py = Wrap01(V) * Size - 0.5f;
		const float Pz = Wrap01(W) * Size - 0.5f;
		const int32 X0 = FMath::FloorToInt(Px);
		const int32 Y0 = FMath::FloorToInt(Py);
		const int32 Z0 = FMath::FloorToInt(Pz);
		const float Tx = Px - X0;
		const float Ty = Py - Y0;
		const float Tz = Pz - Z0;

		FVector4f Sum(0.0f, 0.0f, 0.0f, 0.0f);
		for (int32 dz = 0; dz < 2; ++dz)
		{
			const int32 Plane = PosMod(Z0 + dz, Size) * Size;
			const float Wz = (dz ? Tz : (1.0f - Tz));
			for (int32 dy = 0; dy < 2; ++dy)
			{
				const int32 Row = (Plane + PosMod(Y0 + dy, Size)) * Size;
				const float Wyz = (dy ? Ty : (1.0f - Ty)) * Wz;
				for (int32 dx = 0; dx < 2; ++dx)
				{
					const int32 Idx = (Row + PosMod(X0 + dx, Size)) * 4;
					const float Weight = (dx ? Tx : (1.0f - Tx)) * Wyz / 255.0f;
					Sum.X += Bytes[Idx + 0] * Weight;
					Sum.Y += Bytes[Idx + 1] * Weight;
					Sum.Z += Bytes[Idx + 2] * Weight;
					Sum.W += Bytes[Idx + 3] * Weight;
				}
			}
		}
		return Sum;
	}

	FORCEINLINE uint8 ToByte(float V)
	{
		return static_cast<uint8>(FMath::RoundToInt(FMath::Clamp(V, 0.0f, 1.0f) * 255.0f));
	}
}

FTailfinCloudNoiseResources& FTailfinCloudNoiseResources::Get()
{
	static FTailfinCloudNoiseResources Instance;
	return Instance;
}

FTailfinCloudNoiseResources::FTailfinCloudNoiseResources()
{
	BuildNoise3D();
	BuildDetail3D();
	BuildWeatherMap();
	BuildBlueNoise();
}

void FTailfinCloudNoiseResources::BuildNoise3D()
{
	const int32 N = TailfinConstants::Noise3DSize;
	const int32 LowGrid = 32;
	const int32 HiGrid = 48;

	const TArray<float> W4Grid = SamplePeriodicWorley3DGrid(LowGrid, 4, BuildWorleyPoints3D(4, 1337u));
	const TArray<float> W6Grid = SamplePeriodicWorley3DGrid(LowGrid, 6, BuildWorleyPoints3D(6, 4219u));
	const TArray<float> W11Grid = SamplePeriodicWorley3DGrid(HiGrid, 11, BuildWorleyPoints3D(11, 7919u));
	const TArray<float> W18Grid = SamplePeriodicWorley3DGrid(HiGrid, 18, BuildWorleyPoints3D(18, 15485u));

	FMulberry32 Rng(99173u);
	TArray<float> Val4, Val8, Val16;
	Val4.SetNumUninitialized(4 * 4 * 4);
	for (float& V : Val4) V = Rng.Next();
	Val8.SetNumUninitialized(8 * 8 * 8);
	for (float& V : Val8) V = Rng.Next();
	Val16.SetNumUninitialized(16 * 16 * 16);
	for (float& V : Val16) V = Rng.Next();

	Noise3DBytes.SetNumUninitialized(N * N * N * 4);
	const float InvN = 1.0f / static_cast<float>(N);

	for (int32 z = 0; z < N; ++z)
	{
		const float W = z * InvN;
		const int32 ZBase = z * N * N;
		for (int32 y = 0; y < N; ++y)
		{
			const float V = y * InvN;
			const int32 YZBase = ZBase + y * N;
			for (int32 x = 0; x < N; ++x)
			{
				const float U = x * InvN;
				const int32 VoxelIdx = YZBase + x;

				const float PFbm =
					SamplePeriodicValue3D(U, V, W, 4, Val4) * 0.54f +
					SamplePeriodicValue3D(U + 0.37f, V + 0.19f, W + 0.61f, 8, Val8) * 0.30f +
					SamplePeriodicValue3D(U + 0.71f, V + 0.43f, W + 0.29f, 16, Val16) * 0.16f;

				const float W4 = TrilinearSample3D(W4Grid, LowGrid, U, V, W);
				const float W6 = TrilinearSample3D(W6Grid, LowGrid, U, V, W);
				const float W11 = TrilinearSample3D(W11Grid, HiGrid, U, V, W);
				const float W18 = TrilinearSample3D(W18Grid, HiGrid, U, V, W);

				const float WorleyMacro = W4 * 0.6f + W6 * 0.4f;
				const float LowBound = (1.0f - WorleyMacro) * 0.72f;
				const float PerlinWorley = FMath::Clamp((PFbm - LowBound) / (1.0f - LowBound + 1e-4f), 0.0f, 1.0f);
				const float BaseShape = FMath::Clamp(PerlinWorley * 0.62f + WorleyMacro * 0.38f, 0.0f, 1.0f);

				const int32 OutIdx = VoxelIdx * 4;
				Noise3DBytes[OutIdx + 0] = ToByte(BaseShape);
				Noise3DBytes[OutIdx + 1] = ToByte(W6);
				Noise3DBytes[OutIdx + 2] = ToByte(W11);
				Noise3DBytes[OutIdx + 3] = ToByte(W18);
			}
		}
	}
}

void FTailfinCloudNoiseResources::BuildDetail3D()
{
	const int32 N = TailfinConstants::Detail3DSize;
	const int32 LowGrid = 32;
	const int32 HiGrid = 48;

	const TArray<float> D5Grid = SamplePeriodicWorley3DGrid(LowGrid, 5, BuildWorleyPoints3D(5, 21013u));
	const TArray<float> D10Grid = SamplePeriodicWorley3DGrid(HiGrid, 10, BuildWorleyPoints3D(10, 37199u));
	const TArray<float> D18Grid = SamplePeriodicWorley3DGrid(HiGrid, 18, BuildWorleyPoints3D(18, 54881u));

	FMulberry32 Rng(61333u);
	TArray<float> Val8, Val16;
	Val8.SetNumUninitialized(8 * 8 * 8);
	for (float& V : Val8) V = Rng.Next();
	Val16.SetNumUninitialized(16 * 16 * 16);
	for (float& V : Val16) V = Rng.Next();

	const float InvN = 1.0f / static_cast<float>(N);
	TArray<float> Billows, Potential;
	Billows.SetNumUninitialized(N * N * N);
	Potential.SetNumUninitialized(N * N * N);

	for (int32 z = 0; z < N; ++z)
	{
		const float W = z * InvN;
		const int32 ZBase = z * N * N;
		for (int32 y = 0; y < N; ++y)
		{
			const float V = y * InvN;
			const int32 YZBase = ZBase + y * N;
			for (int32 x = 0; x < N; ++x)
			{
				const float U = x * InvN;
				const int32 Idx = YZBase + x;
				const float R = TrilinearSample3D(D5Grid, LowGrid, U, V, W);
				const float G = TrilinearSample3D(D10Grid, HiGrid, U, V, W);
				const float B = TrilinearSample3D(D18Grid, HiGrid, U, V, W);
				const float Wisp =
					SamplePeriodicValue3D(U, V, W, 8, Val8) * 0.56f +
					SamplePeriodicValue3D(U, V, W, 16, Val16) * 0.44f;
				Potential[Idx] = Wisp;
				Billows[Idx] = R * 0.61f + G * 0.32f + B * 0.21f + (Wisp - 0.5f) * 0.38f;
			}
		}
	}

	auto At = [&Potential, N](int32 x, int32 y, int32 z) -> float
	{
		const int32 M = N - 1;
		return Potential[((z & M) * N + (y & M)) * N + (x & M)];
	};

	Detail3DBytes.SetNumUninitialized(N * N * N * 4);
	for (int32 z = 0; z < N; ++z)
	{
		for (int32 y = 0; y < N; ++y)
		{
			for (int32 x = 0; x < N; ++x)
			{
				const float CurlX =
					At(x, y + 1, z) - At(x, y - 1, z) -
					At(x + 15, y + 31, z + 8) + At(x + 15, y + 31, z + 6);
				const float CurlY =
					At(x + 34, y + 9, z + 26) - At(x + 34, y + 9, z + 24) -
					At(x + 1, y, z) + At(x - 1, y, z);
				const float CurlZ =
					At(x + 16, y + 31, z + 7) - At(x + 14, y + 31, z + 7) -
					At(x + 34, y + 10, z + 25) + At(x + 34, y + 8, z + 25);

				const int32 Base = ((z * N + y) * N + x) * 4;
				const float Warped = TrilinearSample3D(
					Billows,
					N,
					1.0f + (x + 4.8f * CurlX) * InvN,
					1.0f + (y + 4.8f * CurlY) * InvN,
					1.0f + (z + 4.8f * CurlZ) * InvN);

				Detail3DBytes[Base + 0] = ToByte(Warped);
				Detail3DBytes[Base + 1] = ToByte(0.5f + CurlX * 1.65f);
				Detail3DBytes[Base + 2] = ToByte(0.5f + CurlY * 1.65f);
				Detail3DBytes[Base + 3] = ToByte(0.5f + CurlZ * 1.65f);
			}
		}
	}
}

void FTailfinCloudNoiseResources::BuildWeatherMap()
{
	const int32 S = TailfinConstants::WeatherTexSize;
	WeatherMapBytes.SetNumUninitialized(S * S * 4);

	const TArray<float> G2 = BuildPeriodicGrid2D(2, 1777u);
	const TArray<float> G3 = BuildPeriodicGrid2D(3, 2411u);
	const TArray<float> G4 = BuildPeriodicGrid2D(4, 3011u);
	const TArray<float> G8 = BuildPeriodicGrid2D(8, 5023u);
	const TArray<float> G16 = BuildPeriodicGrid2D(16, 8017u);
	const TArray<float> G32 = BuildPeriodicGrid2D(32, 12041u);
	const TArray<float> GTower = BuildPeriodicGrid2D(5, 20021u);
	const TArray<float> GTop = BuildPeriodicGrid2D(7, 31019u);

	for (int32 y = 0; y < S; ++y)
	{
		const float V = static_cast<float>(y) / static_cast<float>(S);
		const int32 RowBase = y * S;
		for (int32 x = 0; x < S; ++x)
		{
			const float U = static_cast<float>(x) / static_cast<float>(S);

			const float WarpU =
				(SamplePeriodicValue2D(U, V, 2, G2) - 0.5f) * 0.15f +
				(SamplePeriodicValue2D(U + 0.13f, V + 0.41f, 4, G4) - 0.5f) * 0.095f;
			const float WarpV =
				(SamplePeriodicValue2D(U + 0.37f, V + 0.19f, 2, G2) - 0.5f) * 0.15f +
				(SamplePeriodicValue2D(U + 0.59f, V + 0.07f, 4, G4) - 0.5f) * 0.095f;
			const float Wu = U + WarpU;
			const float Wv = V + WarpV;

			const float N2 = SamplePeriodicValue2D(Wu, Wv, 2, G2);
			const float N3 = SamplePeriodicValue2D(Wu + 0.23f, Wv + 0.61f, 3, G3);
			const float N4 = SamplePeriodicValue2D(Wu + 0.41f, Wv + 0.17f, 4, G4);
			const float N8 = SamplePeriodicValue2D(Wu + 0.67f, Wv + 0.53f, 8, G8);
			const float N16 = SamplePeriodicValue2D(Wu + 0.19f, Wv + 0.83f, 16, G16);
			const float N32 = SamplePeriodicValue2D(Wu + 0.73f, Wv + 0.37f, 32, G32);

			const float SynopticFront = N2 * 0.52f + N3 * 0.48f;
			const float DryBreakMask = TailfinMath::SmoothStep(SynopticFront, 0.26f, 0.64f);
			const float ClusterField = N4 * 0.5f + N8 * 0.34f + N16 * 0.16f;

			const float RawCov = ClusterField * (0.38f + 0.62f * DryBreakMask) + SynopticFront * 0.25f;
			const float Cov = FMath::Clamp((RawCov - 0.17f) / 0.54f, 0.0f, 1.0f);

			const float TowerNoise =
				SamplePeriodicValue2D(Wu, Wv, 5, GTower) * 0.56f +
				SamplePeriodicValue2D(Wu + 0.19f, Wv + 0.31f, 16, G16) * 0.28f +
				DryBreakMask * 0.16f;
			const float Tower = FMath::Clamp((TowerNoise - 0.28f) / 0.48f, 0.0f, 1.0f);

			const float TopRaw =
				SamplePeriodicValue2D(Wu, Wv, 7, GTop) * 0.42f + Tower * 0.42f + DryBreakMask * 0.16f;
			const float TopHeight = 0.24f + 0.76f * FMath::Pow(FMath::Clamp(TopRaw, 0.0f, 1.0f), 1.28f);

			const float FineMod = 0.5f + 0.5f * (N8 * 0.32f + N16 * 0.42f + N32 * 0.26f);

			const int32 Idx = (RowBase + x) * 4;
			WeatherMapBytes[Idx + 0] = ToByte(Cov);
			WeatherMapBytes[Idx + 1] = ToByte(Tower);
			WeatherMapBytes[Idx + 2] = ToByte(TopHeight);
			WeatherMapBytes[Idx + 3] = ToByte(FineMod);
		}
	}
}

void FTailfinCloudNoiseResources::BuildBlueNoise()
{
	constexpr int32 SideBits = 6;
	constexpr int32 Side = 1 << SideBits; // 64
	constexpr int32 Mask = Side - 1;
	constexpr int32 Count = Side * Side;
	constexpr int32 Radius = 5;

	TArray<float> Energy;
	Energy.SetNumZeroed(Count);
	TArray<uint8> Occupied;
	Occupied.SetNumZeroed(Count);
	TArray<uint16> Ranks;
	Ranks.SetNumZeroed(Count);

	float Kernel[2 * Radius + 1];
	for (int32 i = 0; i <= 2 * Radius; ++i)
	{
		const float D = static_cast<float>(i - Radius) / 1.55f;
		Kernel[i] = FMath::Exp(-0.5f * D * D);
	}

	auto Toggle = [&](int32 Index, uint8 Value)
	{
		Occupied[Index] = Value;
		const int32 X = Index & Mask;
		const int32 Y = Index >> SideBits;
		const float Sign = static_cast<float>(Value * 2 - 1);
		for (int32 dy = -Radius; dy <= Radius; ++dy)
		{
			const int32 Row = ((Y + dy) & Mask) * Side;
			const float Scale = Sign * Kernel[dy + Radius];
			for (int32 dx = -Radius; dx <= Radius; ++dx)
			{
				const int32 P = Row + ((X + dx) & Mask);
				Energy[P] += Scale * Kernel[dx + Radius];
			}
		}
	};

	auto Peak = [&](uint8 Value) -> int32
	{
		float Best = -FLT_MAX;
		int32 BestIdx = 0;
		const float Sign = static_cast<float>(Value * 2 - 1);
		for (int32 P = 0; P < Count; ++P)
		{
			if (Occupied[P] == Value && Energy[P] * Sign > Best)
			{
				Best = Energy[P] * Sign;
				BestIdx = P;
			}
		}
		return BestIdx;
	};

	uint32 Seed = 73u;
	int32 Cnt = 0;
	const int32 Initial = Count >> 3;
	while (Cnt < Initial)
	{
		Seed = Seed * 1664525u + 1013904223u;
		const int32 Index = static_cast<int32>(Seed >> (32 - 2 * SideBits));
		if (Occupied[Index] == 0)
		{
			Toggle(Index, 1);
			++Cnt;
		}
	}

	for (int32 i = 0; i < Initial; ++i)
	{
		const int32 A = Peak(1);
		Toggle(A, 0);
		const int32 B = Peak(0);
		Toggle(B, 1);
		if (A == B) break;
	}

	TArray<uint8> InitialMask = Occupied;
	for (int32 i = Initial - 1; i >= 0; --i)
	{
		const int32 Index = Peak(1);
		Ranks[Index] = static_cast<uint16>(i);
		Toggle(Index, 0);
	}

	FMemory::Memzero(Energy.GetData(), Energy.Num() * sizeof(float));
	for (int32 i = 0; i < Count; ++i)
	{
		if (InitialMask[i] != 0) Toggle(i, 1);
	}

	for (int32 i = Initial; i < Count; ++i)
	{
		const int32 Index = Peak(0);
		Ranks[Index] = static_cast<uint16>(i);
		Toggle(Index, 1);
	}

	BlueNoiseBytes.SetNumUninitialized(Count * 4);
	auto At = [&Ranks](int32 x, int32 y) -> uint8
	{
		return static_cast<uint8>(Ranks[((y & Mask) * Side) + (x & Mask)] >> (2 * SideBits - 8));
	};

	for (int32 y = 0; y < Side; ++y)
	{
		for (int32 x = 0; x < Side; ++x)
		{
			const int32 I = (y * Side + x) * 4;
			BlueNoiseBytes[I + 0] = At(x, y);
			BlueNoiseBytes[I + 1] = At(31 - y, x + 18);
			BlueNoiseBytes[I + 2] = At(x + 13, 47 - y);
			BlueNoiseBytes[I + 3] = At(y + 23, 8 - x);
		}
	}
}

FVector2f FTailfinCloudNoiseResources::GetSubpixelOffset(int32 FrameIndex)
{
	static constexpr int32 Subpixel[8][2] = {
		{  1, -3 },
		{ -1,  3 },
		{  5,  1 },
		{ -3, -5 },
		{ -5,  5 },
		{ -7, -1 },
		{  3,  7 },
		{  7, -7 }
	};
	const int32 Idx = ((FrameIndex % 8) + 8) % 8;
	return FVector2f(Subpixel[Idx][0] / 16.0f, Subpixel[Idx][1] / 16.0f);
}

float FTailfinCloudNoiseResources::SampleCloudDensityOnCpu(
	const FTailfinCloudCpuParams& Params,
	float WorldX,
	float Y,
	float WorldZ) const
{
	if (!Params.bCloudsEnabled) return 0.0f;
	if (Params.ImcCoreStrength > 0.85f) return 0.96f;

	const float X = WorldX + Params.WindOffset.X * TailfinConstants::WeatherWorldSpan;
	const float Z = WorldZ + Params.WindOffset.Y * TailfinConstants::WeatherWorldSpan;

	const float Base = Params.CloudBase;
	const float Top = Params.CloudTop;
	if (Y < Base - 360.0f || Y > Top + 160.0f) return 0.0f;

	const float Storm = Params.StormDarkening;
	const float Cb = TailfinMath::SmoothStep(Storm, 0.24f, 0.56f);
	const float LiftFrac = FMath::Clamp((Y - Base) / FMath::Max(1.0f, Top - Base), 0.0f, 1.0f);
	const float Tilt = LiftFrac * LiftFrac * Cb;

	const float WarpX =
		2230.0f * Tilt +
		FMath::Sin(X * 0.000113f + Z * 0.000067f) * 210.0f +
		FMath::Cos(X * -0.000089f + Z * 0.000137f + 1.37f) * 135.0f +
		FMath::Sin(X * -0.000148f + Z * -0.000073f + 2.61f) * 70.0f;
	const float WarpZ =
		-1450.0f * Tilt +
		FMath::Cos(X * 0.000071f + Z * -0.000119f + 0.83f) * 215.0f +
		FMath::Sin(X * -0.000131f + Z * -0.000083f + 2.19f) * 130.0f +
		FMath::Cos(X * 0.000059f + Z * 0.000157f + 4.07f) * 70.0f;
	const float Wx = X + WarpX;
	const float Wz = Z + WarpZ;

	const FVector4f WA = SamplePeriodicRgba2D(
		WeatherMapBytes, TailfinConstants::WeatherTexSize,
		Wx * TailfinConstants::InvWeatherWorldSpan,
		Wz * TailfinConstants::InvWeatherWorldSpan);

	const float RotX = Wx * TailfinConstants::CloudRot37Cos - Wz * TailfinConstants::CloudRot37Sin;
	const float RotZ = Wx * TailfinConstants::CloudRot37Sin + Wz * TailfinConstants::CloudRot37Cos;
	const FVector4f WB = SamplePeriodicRgba2D(
		WeatherMapBytes, TailfinConstants::WeatherTexSize,
		RotX * TailfinConstants::InvWeatherWorldSpan * TailfinConstants::CloudGoldenInv + 0.31f,
		RotZ * TailfinConstants::InvWeatherWorldSpan * TailfinConstants::CloudGoldenInv + 0.73f);

	const float CellMod =
		FMath::Sin(Wx * 0.000173f - Wz * 0.000119f + 0.9f) * 0.55f +
		FMath::Cos(Wx * -0.000131f - Wz * 0.000197f + 2.3f) * 0.45f;

	const float WeatherR = FMath::Clamp(WA.X * (0.76f + 0.48f * WB.X + CellMod * 0.08f), 0.0f, 1.0f);
	const float WeatherG = FMath::Clamp(WA.Y * (0.74f + 0.54f * WB.Y), 0.0f, 1.0f);
	const float WeatherB = FMath::Clamp(WA.Z * (0.8f + 0.4f * WB.Z) + CellMod * 0.07f, 0.2f, 1.0f);
	const float WeatherA = WA.W * 0.76f + WB.W * 0.24f;

	const float WeatherBaseVar = FMath::Clamp((WeatherA - 0.75f) * 2.8f, -1.0f, 1.0f);
	const float BaseWaveFbm =
		(FMath::Sin(X * 0.00043f + Z * 0.00027f + WarpX * 0.0022f) +
		 FMath::Cos(X * -0.00033f + Z * 0.00053f + WarpZ * 0.0022f + 1.4f) +
		 FMath::Sin(X * 0.00081f - Z * 0.00067f + 2.7f) * 0.5f) * 0.4f;
	const float BaseLift = FMath::Clamp(WeatherBaseVar * 210.0f + BaseWaveFbm * 195.0f, -320.0f, 320.0f);
	const float EffectiveBase = Base + BaseLift;

	const float HRaw = (Y - EffectiveBase) / FMath::Max(450.0f, Top - EffectiveBase);

	const float DxHero = X - Params.HeroClearPos.X;
	const float DzHero = Z - Params.HeroClearPos.Y;
	const float HeroDist = FMath::Sqrt(DxHero * DxHero + DzHero * DzHero);
	const float HeroWindow = TailfinMath::SmoothStep(HeroDist, 1100.0f, 3400.0f);
	const float ClearFactor = FMath::Lerp(1.0f, HeroWindow, Params.HeroClearance);

	const float VfrClusterWeight = FMath::Clamp(
		1.0f - FMath::Max(Params.OvercastMix * 2.2f, Params.StormDarkening * 2.5f), 0.0f, 1.0f);
	const float RotCX = Wx * TailfinConstants::CloudRot58Cos - Wz * TailfinConstants::CloudRot58Sin;
	const float RotCZ = Wx * TailfinConstants::CloudRot58Sin + Wz * TailfinConstants::CloudRot58Cos;
	const FVector4f WC = SamplePeriodicRgba2D(
		WeatherMapBytes, TailfinConstants::WeatherTexSize,
		RotCX * TailfinConstants::InvWeatherWorldSpan * TailfinConstants::CloudClusterScale + 0.67f,
		RotCZ * TailfinConstants::InvWeatherWorldSpan * TailfinConstants::CloudClusterScale + 0.29f);

	const float ClusterMask = TailfinMath::SmoothStep(WC.X, 0.22f, 0.78f);
	const float VfrBreakStrength =
		VfrClusterWeight *
		TailfinMath::SmoothStep(Params.CloudCoverage, 0.14f, 0.42f) *
		(1.0f - TailfinMath::SmoothStep(Params.CloudCoverage, 0.62f, 0.96f));
	const float ClusterGain = FMath::Lerp(1.0f, FMath::Lerp(0.32f, 1.26f, ClusterMask), VfrBreakStrength);

	const float StormCellBoost = TailfinMath::SmoothStep(WeatherG, 0.22f, 0.76f) * Storm * 0.58f;
	const float SynopticCov = FMath::Clamp(
		WeatherR * ClusterGain * ClearFactor + StormCellBoost + WeatherG * 0.1f, 0.0f, 1.0f);
	const float StratusFill =
		Params.OvercastMix * Params.OvercastMix * 0.5f *
		TailfinMath::SmoothStep(Params.CloudCoverage, 0.72f, 0.98f);
	const float BaseCov = FMath::Max(FMath::Lerp(SynopticCov, 1.0f, StratusFill), Params.ImcCoreStrength * 0.96f);
	const float Threshold = FMath::Clamp(1.0f - Params.CloudCoverage, 0.05f, 0.9f);
	const float Cov = FMath::Clamp((BaseCov - Threshold) / FMath::Max(1.0f - Threshold, 0.1f), 0.0f, 1.0f);

	const float VariedTop = FMath::Lerp(WeatherB, WC.Z, 0.45f);
	const float VfrDomeTop = FMath::Clamp(
		VariedTop * FMath::Lerp(0.64f, 1.12f, ClusterMask) * FMath::Lerp(0.64f, 1.16f, WC.Y) + 0.16f,
		0.38f, 1.0f);
	const float Updraft = TailfinMath::SmoothStep(
		WeatherG * 0.37f + WC.Y * 0.35f + (WC.W - 0.73f) * 0.9f + 0.12f, 0.36f, 0.87f);
	const float StormTowerTop =
		FMath::Lerp(0.34f, 0.99f, TailfinMath::SmoothStep(Updraft, 0.25f, 1.03f)) + (WeatherB - 0.55f) * 0.39f;
	const float BaseLocalTop = FMath::Lerp(FMath::Lerp(WeatherB, VfrDomeTop, VfrClusterWeight), StormTowerTop, Cb);
	const float CovDomeShape = FMath::Lerp(0.44f, 1.0f, FMath::Sqrt(FMath::Max(Cov, 0.0001f)));
	const float Thermal = TailfinMath::SmoothStep(WC.W * 0.72f + WC.Y * 0.28f, 0.56f, 0.89f);
	const float Cap = FMath::Lerp(1.0f, FMath::Lerp(0.48f, 1.13f, Thermal), VfrBreakStrength);
	const float TaperedTop = FMath::Lerp(BaseLocalTop, BaseLocalTop * CovDomeShape * Cap, VfrClusterWeight);
	const float LocalTop = FMath::Lerp(TaperedTop, 1.0f, Params.ImcCoreStrength);
	const float H = FMath::Clamp(HRaw / FMath::Max(LocalTop, 0.18f), 0.0f, 1.0f);

	const float Sheet = TailfinMath::SmoothStep(Params.OvercastMix, 0.15f, 0.85f);
	const float Normalized = FMath::Clamp(HRaw, 0.0f, 1.0f);
	const float Shear = Normalized * Normalized * (270.0f + Sheet * 440.0f + Cb * 1200.0f);
	const float Scale = FMath::Lerp(1.0f / 8050.0f, 1.0f / 8700.0f, Cb);
	const float Sx = (FMath::Lerp(Wx, Wx * 0.64f - Wz * 0.43f, Sheet) + Shear) * Scale;
	const float Sy = Y * Scale * FMath::Lerp(0.84f - Cb * 0.23f, 1.45f, Sheet);
	const float Sz = (FMath::Lerp(Wz, Wx * 0.63f + Wz * 0.95f, Sheet) - Shear * 0.68f) * Scale;

	const FVector4f Sec = SamplePeriodicRgba3D(
		Noise3DBytes, TailfinConstants::Noise3DSize,
		(Sx * TailfinConstants::CloudRot37Cos - Sz * TailfinConstants::CloudRot37Sin) * TailfinConstants::CloudGoldenInv + 0.37f,
		Sy * 0.8f * TailfinConstants::CloudGoldenInv + 0.19f,
		(Sx * TailfinConstants::CloudRot37Sin + Sz * TailfinConstants::CloudRot37Cos) * TailfinConstants::CloudGoldenInv + 0.61f);
	const FVector4f Pri = SamplePeriodicRgba3D(
		Noise3DBytes, TailfinConstants::Noise3DSize,
		Sx + (Sec.Y - 0.44f) * 0.15f,
		Sy + (Sec.Z - 0.44f) * 0.115f,
		Sz + (Sec.W - 0.44f) * 0.145f);

	const float Convection =
		(Pri.X - 0.288f) * 0.48f +
		(Pri.Y - 0.442f) * 0.27f +
		(Pri.Z - 0.447f) * 0.20f +
		(Pri.W - 0.445f) * 0.14f +
		(Sec.X - 0.288f) * 0.29f;

	const float Tower =
		(Cov - 0.635f) * 0.87f + Convection * 1.15f + 0.045f -
		H * H * 0.255f -
		TailfinMath::SmoothStep(HRaw / FMath::Max(LocalTop, 0.18f), 0.72f, 1.08f) * 0.66f;
	const float Feeder =
		(Cov - 0.505f) * 0.62f + Convection * 0.68f + (WeatherA - 0.76f) * 0.48f -
		TailfinMath::SmoothStep(Normalized, 0.099f, 0.32f) * 0.85f - 0.095f;
	const float Cell = Updraft * 0.6f + Cov * 0.4f;
	const float Anvil = Cb * TailfinMath::SmoothStep(Normalized, 0.56f, 0.83f) * TailfinMath::SmoothStep(Cell, 0.65f, 1.0f);
	const float Crest = 0.73f + WeatherB * 0.21f + (WC.Z - 0.52f) * 0.16f;
	const float Falloff = TailfinMath::SmoothStep(Normalized, Crest - 0.102f, Crest + 0.1f);
	const float StormCrest =
		Cell - 0.828f - Normalized * 0.16f + Anvil * 0.183f + Convection * 0.54f - Falloff * 0.63f - (1.0f - Cb);
	const float Banks = (FMath::Max3(Tower, Feeder, StormCrest) - (1.0f - ClearFactor) * Cb * 0.77f) * 1.28f;
	const float Inversion = 0.405f + WeatherB * 0.35f + WC.Z * 0.16f + (Cov - 0.68f) * 0.26f + Convection * 0.526f;
	const float Stratus = (Inversion - HRaw) * 1.76f - (1.0f - TailfinMath::SmoothStep(Cov, 0.25f, 0.55f)) * 0.32f;
	const float DrySlot = (1.0f - WeatherG) * 0.39f + (1.0f - WC.Y) * 0.24f;
	const float Lower = FMath::Lerp(
		HRaw * 4.0f - 0.12f + Convection * 0.43f,
		HRaw * 2.85f - DrySlot + Convection * 1.43f,
		Sheet);
	const float Upper = (1.0f - HRaw) * 3.5f - 0.16f;
	const float Field = FMath::Min3(Lower, Upper, FMath::Lerp(Banks, Stratus, Sheet));
	if (Field < -0.264f || Normalized <= 0.0f || Normalized >= 1.0f) return 0.0f;

	const float Dx = X * (1.0f - Sheet * 0.12f);
	const float Dy = Y * (1.0f + Sheet * 0.52f + Storm * 0.12f * TailfinMath::SmoothStep(Normalized, 0.73f, 0.94f));
	const FVector4f Large = SamplePeriodicRgba3D(
		Detail3DBytes, TailfinConstants::Detail3DSize,
		Dx / 2970.0f, Dy / 2970.0f, Z / 2970.0f);
	const FVector4f Medium = SamplePeriodicRgba3D(
		Detail3DBytes, TailfinConstants::Detail3DSize,
		(Dx * 0.8f - Z * 0.6f) / 946.0f + (Large.Y - 0.5f) * 0.13f,
		(Dx * 0.36f + Dy * 0.8f + Z * 0.48f) / 946.0f + (Large.Z - 0.5f) * 0.13f,
		(Dx * 0.48f - Dy * 0.6f + Z * 0.64f) / 946.0f + (Large.W - 0.5f) * 0.13f);

	const float Humidity = Field + (Large.X - 0.5f) * 0.455f + (Medium.X - 0.5f) * 0.237f;
	const float Fade = TailfinMath::SmoothStep(Normalized, 0.0f, 0.045f) * (1.0f - TailfinMath::SmoothStep(Normalized, 0.93f, 1.0f));
	return TailfinMath::SmoothStep(Humidity, -0.028f, 0.214f) * Fade;
}

float FTailfinCloudNoiseResources::AircraftLightTransmission(
	const FTailfinCloudCpuParams& Params,
	const FVector3f& OriginTF,
	const FVector3f& DirectionTF) const
{
	if (!Params.bCloudsEnabled) return 1.0f;

	constexpr float Reach = 36000.0f;
	const float Headroom = Params.CloudTop + 160.0f - OriginTF.Y;
	if (Headroom <= FMath::Min(0.0f, DirectionTF.Y * Reach))
	{
		return 1.0f;
	}

	const float Distance = DirectionTF.Y > 0.0f
		? FMath::Min(Reach, Headroom / DirectionTF.Y)
		: Reach;

	float OpticalDepth = 0.0f;
	float Start = 0.0f;
	for (int32 i = 1; i <= 12; ++i)
	{
		const float Frac = static_cast<float>(i) / 12.0f;
		const float End = Distance * Frac * Frac;
		const float T = (Start + End) * 0.5f;
		const float SampleY = OriginTF.Y + T * DirectionTF.Y +
			(T * T * (1.0f - DirectionTF.Y * DirectionTF.Y)) / (2.0f * TailfinConstants::EarthRadiusM);
		const float D = SampleCloudDensityOnCpu(
			Params,
			OriginTF.X + T * DirectionTF.X,
			SampleY,
			OriginTF.Z + T * DirectionTF.Z);
		OpticalDepth += (D * (End - Start)) / 780.0f;
		if (OpticalDepth >= 4.0f) break;
		Start = End;
	}

	return 0.08f + 0.92f * FMath::Exp(-OpticalDepth);
}
