cbuffer SkyboxBuffer : register(b0)
{
	float4x4 ViewProjection;
	float3 lightDirection;
	float _pad0;
};

struct VertexInput
{
	float3 Position : POSITION;
};

struct PixelInput
{
	float4 Position : SV_POSITION;
	float3 worldDir : TEXCOORD0;
};

PixelInput VSMain(VertexInput input)
{
	PixelInput output;
	output.Position = mul(float4(input.Position, 1.0f), ViewProjection);
	output.Position = output.Position.xyww;
	output.worldDir = input.Position;
	return output;
}

float3 SafeNormalize(float3 value, float3 fallback)
{
	const float lengthSquared = dot(value, value);
	return lengthSquared > 1.0e-8f ? value * rsqrt(lengthSquared) : fallback;
}

float3 SampleEnvironment(float3 dir)
{
	const float horizon = saturate(dir.y);
	const float ground = saturate(-dir.y);
	const float3 horizonHaze = float3(0.58f, 0.72f, 0.86f);
	const float3 deepSkyBlue = float3(0.08f, 0.28f, 0.62f);
	const float3 groundBounce = float3(0.075f, 0.09f, 0.12f);
	const float3 sky = lerp(horizonHaze, deepSkyBlue, smoothstep(0.0f, 0.85f, horizon));
	const float3 groundColor = lerp(horizonHaze, groundBounce, smoothstep(0.0f, 0.85f, ground));
	float3 environment = dir.y >= 0.0f ? sky : groundColor;

	const float3 sunDir = SafeNormalize(lightDirection, float3(0.0f, 1.0f, 0.0f));
	const float sunAlignment = saturate(dot(dir, sunDir));
	const float sunDisc = pow(sunAlignment, 256.0f);
	const float sunGlow = pow(sunAlignment, 16.0f) * 0.25f;
	environment += float3(1.0f, 0.78f, 0.52f) * (sunDisc + sunGlow);
	return environment;
}

float4 PSMain(PixelInput input) : SV_TARGET
{
	const float3 dir = normalize(input.worldDir);
	const float3 linearColor = SampleEnvironment(dir);
	return float4(pow(max(linearColor, 0.0f), 1.0f / 2.2f), 1.0f);
}
