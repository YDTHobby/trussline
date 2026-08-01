// This shader used to be written against the fixed-function pipeline: it called
// ftransform() and read gl_Vertex, and declared no uniforms at all. But
// StdQuad_vp.program has always declared
//
//     param_named_auto worldViewProj worldviewproj_matrix
//
// for it, and OGRE 14 resolves that binding when the program finishes loading
// (GpuProgramUsage::recreateParameters -> copyMatchingNamedConstantsFrom ->
// findAutoConstantEntry). With no such uniform present the lookup throws
// "Parameter called worldViewProj does not exist", which killed startup.
//
// Transform explicitly instead. This matches OGRE 14's own StdQuad_vp.glsl and
// our sibling StdQuad_vp.glsles, and it drops a fixed-function dependency that
// had to go regardless: ftransform() and gl_Vertex exist in neither GLSL ES nor
// any core profile, so this could never have worked on Android.
//
// The varying stays named `uv`: RoR's compositor fragment shaders pair with
// this one by that name, so renaming it to OGRE's `oUv0` would break them.

attribute vec4 vertex;
uniform mat4 worldViewProj;

varying vec2 uv;

void main()
{
	gl_Position = worldViewProj * vertex;

	vec2 inPos = sign(vertex.xy);

	uv = (vec2(inPos.x, -inPos.y) + 1.0)/2.0;
}
