cbuffer TransformBuffer : register(b0)
{
	float4x4 WorldViewProj;
	float4x4 World;
};

struct VertexInput
{
	float3 Position : POSITION;
	float3 Normal : NORMAL;
	float2 UV : TEXCOORD0;
	float4 Color : COLOR;
};

struct PixelInput
{
	float4 Position : SV_POSITION;
	float3 Normal : NORMAL;
	float2 UV : TEXCOORD0;
	float4 Color : COLOR;
};

PixelInput VSMain(VertexInput input)
{
	PixelInput output;
	output.Position = mul(float4(input.Position, 1.0f), WorldViewProj);
	output.Normal = normalize(mul(float4(input.Normal, 0.0f), World).xyz);
	output.UV = input.UV;
	output.Color = input.Color;
	return output;
}

float4 PSMain(PixelInput input) : SV_TARGET
{
	const float3 lightDirection = normalize(float3(-0.4f, 0.8f, -0.5f));
	const float diffuse = saturate(dot(normalize(input.Normal), lightDirection));
	const float lighting = 0.25f + 0.75f * diffuse;
	return float4(input.Color.rgb * lighting, input.Color.a);
}
