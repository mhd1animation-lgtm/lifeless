cbuffer SkyboxBuffer : register(b0)
{
	float4x4 ViewProjection;
	float4x4 InverseView;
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
	float3 Direction : TEXCOORD0;
};

PixelInput VSMain(VertexInput input)
{
	PixelInput output;
	output.Position = mul(float4(input.Position, 1.0f), ViewProjection);
	output.Position = output.Position.xyww;
	output.Direction = mul(float4(input.Position, 0.0f), InverseView).xyz;
	return output;
}

float3 SafeNormalize(float3 value, float3 fallback)
{
	const float lengthSquared = dot(value, value);
	return lengthSquared > 1.0e-8f ? value * rsqrt(lengthSquared) : fallback;
}

float3 SampleEnvironment(float3 direction)
{
	const float3 dir = SafeNormalize(direction, float3(0.0f, 1.0f, 0.0f));
	const float3 horizonHaze = float3(0.58f, 0.72f, 0.86f);
	const float3 deepSkyBlue = float3(0.08f, 0.28f, 0.62f);
	const float3 groundBounce = float3(0.075f, 0.09f, 0.12f);
	const float3 sky = lerp(horizonHaze, deepSkyBlue, smoothstep(0.0f, 0.85f, max(dir.y, 0.0f)));
	float3 environment = lerp(groundBounce, sky, smoothstep(-0.08f, 0.08f, dir.y));

	const float sunAlignment = saturate(dot(dir, SafeNormalize(lightDirection, float3(0.0f, 1.0f, 0.0f))));
	const float sunDisc = smoothstep(0.9995f, 0.9998f, sunAlignment) * 2.5f;
	const float sunGlow = pow(sunAlignment, 48.0f) * 0.45f + pow(sunAlignment, 256.0f) * 1.25f;
	environment += float3(1.0f, 0.78f, 0.52f) * (sunDisc + sunGlow);
	return environment;
}

float4 PSMain(PixelInput input) : SV_TARGET
{
	const float3 linearColor = SampleEnvironment(input.Direction);
	return float4(pow(max(linearColor, 0.0f), 1.0f / 2.2f), 1.0f);
}
