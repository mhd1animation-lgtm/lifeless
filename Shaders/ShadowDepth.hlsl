cbuffer TransformBuffer : register(b0)
{
	float4x4 WorldViewProjection;
	float4x4 World;
	float4x4 LightWorldViewProj;
};

struct VertexInput
{
	float3 Position : POSITION;
};

float4 VSMain(VertexInput input) : SV_POSITION
{
	return mul(float4(input.Position, 1.0f), LightWorldViewProj);
}
