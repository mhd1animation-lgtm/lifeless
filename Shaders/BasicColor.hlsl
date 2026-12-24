cbuffer TransformBuffer : register(b0)
{
	float4x4 WorldViewProj;
	float4x4 World;
	float4x4 LightWorldViewProj;
};

cbuffer MaterialLightingBuffer : register(b1)
{
	float3 lightDirection;
	float lightIntensity;
	float3 lightColor;
	float ambientIntensity;
	float3 cameraPosition;
	float _pad0;
	float4 baseColorFactor;
	float metallicFactor;
	float roughnessFactor;
	float useNormalMap;
	float iblIntensity;
	float shadowBias;
	float enableShadows;
	float2 _pad1;
};

Texture2D gBaseColor : register(t0);
Texture2D gNormalMap : register(t1);
Texture2D gMetallicRoughness : register(t2);
Texture2D<float> gShadowMap : register(t3);
SamplerState gSampler : register(s0);
SamplerComparisonState gShadowSampler : register(s1);

struct VertexInput
{
	float3 Position : POSITION;
	float3 Normal : NORMAL;
	float2 UV : TEXCOORD0;
	float4 Color : COLOR;
	float4 Tangent : TANGENT;
};

struct PixelInput
{
	float4 Position : SV_POSITION;
	float3 WorldPos : TEXCOORD1;
	float4 LightSpacePos : TEXCOORD2;
	float3 WorldNormal : NORMAL;
	float4 WorldTangent : TANGENT;
	float2 UV : TEXCOORD0;
	float4 Color : COLOR;
};

PixelInput VSMain(VertexInput input)
{
	PixelInput output;
	output.Position = mul(float4(input.Position, 1.0f), WorldViewProj);
	output.WorldPos = mul(float4(input.Position, 1.0f), World).xyz;
	output.LightSpacePos = mul(float4(input.Position, 1.0f), LightWorldViewProj);
	output.WorldNormal = normalize(mul(float4(input.Normal, 0.0f), World).xyz);
	output.WorldTangent = float4(mul(float4(input.Tangent.xyz, 0.0f), World).xyz, input.Tangent.w);
	output.UV = input.UV;
	output.Color = input.Color;
	return output;
}

float3 SafeNormalize(float3 value, float3 fallback)
{
	const float lengthSquared = dot(value, value);
	return lengthSquared > 1.0e-8f ? value * rsqrt(lengthSquared) : fallback;
}

float3 FresnelSchlick(float cosine, float3 f0)
{
	return f0 + (1.0f - f0) * pow(1.0f - saturate(cosine), 5.0f);
}

float DistributionGGX(float normalDotHalf, float roughness)
{
	const float alpha = roughness * roughness;
	const float alphaSquared = alpha * alpha;
	const float denominator = normalDotHalf * normalDotHalf * (alphaSquared - 1.0f) + 1.0f;
	return alphaSquared / max(3.14159265f * denominator * denominator, 1.0e-7f);
}

float GeometrySchlickGGX(float normalDotDirection, float roughness)
{
	const float k = (roughness + 1.0f) * (roughness + 1.0f) / 8.0f;
	return normalDotDirection / max(normalDotDirection * (1.0f - k) + k, 1.0e-7f);
}

float3 AcesToneMap(float3 color)
{
	return saturate((color * (2.51f * color + 0.03f)) / (color * (2.43f * color + 0.59f) + 0.14f));
}

float CalcShadowFactor(float4 lightSpacePos, float3 normal, float3 lightDir)
{
	if (lightSpacePos.w <= 0.0f)
	{
		return 1.0f;
	}

	const float3 projCoords = lightSpacePos.xyz / lightSpacePos.w;
	const float3 shadowCoords = float3(
		projCoords.x * 0.5f + 0.5f,
		-projCoords.y * 0.5f + 0.5f,
		projCoords.z);
	const float bias = max(shadowBias * (1.0f - saturate(dot(normal, lightDir))), 0.0001f);
	if (shadowCoords.x < 0.0f || shadowCoords.x > 1.0f
		|| shadowCoords.y < 0.0f || shadowCoords.y > 1.0f
		|| shadowCoords.z < 0.0f || shadowCoords.z > 1.0f)
	{
		return 1.0f;
	}

	const float texelSize = 1.0f / 2048.0f;
	float shadow = 0.0f;
	[unroll]
	for (int y = -1; y <= 1; ++y)
	{
		[unroll]
		for (int x = -1; x <= 1; ++x)
		{
			const float2 offset = float2((float)x, (float)y) * texelSize;
			shadow += gShadowMap.SampleCmpLevelZero(gShadowSampler, shadowCoords.xy + offset, shadowCoords.z - bias);
		}
	}
	return shadow / 9.0f;
}

float3 SampleEnvironment(float3 direction, float roughness)
{
	const float3 dir = SafeNormalize(direction, float3(0.0f, 1.0f, 0.0f));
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

	const float3 averageAmbient = (horizonHaze + deepSkyBlue + groundBounce) / 3.0f;
	return lerp(environment, averageAmbient, smoothstep(0.0f, 1.0f, saturate(roughness)));
}

float4 PSMain(PixelInput input) : SV_TARGET
{
	const float4 baseColor = gBaseColor.Sample(gSampler, input.UV) * baseColorFactor * input.Color;
	const float4 metallicRoughness = gMetallicRoughness.Sample(gSampler, input.UV);
	const float roughness = clamp(metallicRoughness.g * roughnessFactor, 0.04f, 1.0f);
	const float metallic = saturate(metallicRoughness.b * metallicFactor);

	float3 normal = SafeNormalize(input.WorldNormal, float3(0.0f, 1.0f, 0.0f));
	if (useNormalMap > 0.5f)
	{
		const float3 tangentNormal = gNormalMap.Sample(gSampler, input.UV).xyz * 2.0f - 1.0f;
		const float3 tangent = SafeNormalize(input.WorldTangent.xyz - normal * dot(normal, input.WorldTangent.xyz), float3(1.0f, 0.0f, 0.0f));
		const float3 bitangent = cross(normal, tangent) * input.WorldTangent.w;
		normal = SafeNormalize(tangent * tangentNormal.x + bitangent * tangentNormal.y + normal * tangentNormal.z, normal);
	}

	const float3 viewDirection = SafeNormalize(cameraPosition - input.WorldPos, normal);
	const float3 lightDir = SafeNormalize(lightDirection, float3(0.0f, 1.0f, 0.0f));
	const float3 halfVector = SafeNormalize(viewDirection + lightDir, normal);
	const float normalDotLight = saturate(dot(normal, lightDir));
	const float normalDotView = saturate(dot(normal, viewDirection));
	const float normalDotHalf = saturate(dot(normal, halfVector));
	const float3 f0 = lerp(float3(0.04f, 0.04f, 0.04f), baseColor.rgb, metallic);
	const float3 fresnel = FresnelSchlick(saturate(dot(halfVector, viewDirection)), f0);
	const float distribution = DistributionGGX(normalDotHalf, roughness);
	const float geometry = GeometrySchlickGGX(normalDotView, roughness) * GeometrySchlickGGX(normalDotLight, roughness);
	const float3 specular = distribution * geometry * fresnel / max(4.0f * normalDotView * normalDotLight, 1.0e-4f);
	const float3 diffuseWeight = (1.0f - fresnel) * (1.0f - metallic);
	const float3 radiance = lightColor * lightIntensity;
	const float shadowFactor = enableShadows > 0.5f ? CalcShadowFactor(input.LightSpacePos, normal, lightDir) : 1.0f;
	const float3 directLighting = (diffuseWeight * baseColor.rgb / 3.14159265f + specular) * radiance * normalDotLight * shadowFactor;
	const float3 diffuseIbl = SampleEnvironment(normal, 1.0f) * baseColor.rgb * (1.0f - metallic) * ambientIntensity;
	const float3 reflectionDirection = reflect(-viewDirection, normal);
	const float3 iblFresnel = f0 + (max(1.0f - roughness, f0) - f0) * pow(1.0f - normalDotView, 5.0f);
	const float3 specularIbl = iblFresnel * SampleEnvironment(reflectionDirection, roughness)
		* (1.0f - roughness * 0.5f) * iblIntensity;
	const float3 mappedColor = AcesToneMap(max(directLighting + diffuseIbl + specularIbl, 0.0f));
	return float4(pow(max(mappedColor, 0.0f), 1.0f / 2.2f), baseColor.a);
}
