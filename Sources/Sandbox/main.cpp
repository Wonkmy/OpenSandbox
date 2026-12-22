#include <OpenSandbox/Core/Sandbox.h>

#include "Sandbox/Experiments/ComputeExperiment.h"
#include "Sandbox/Experiments/DeferredExperiment.h"
#include "Sandbox/Experiments/DeferredReconstructionExperiment.h"
#include "Sandbox/Experiments/IndirectDrawExperiment.h"
#include "Sandbox/Experiments/ParticleExperiment.h"
#include "Sandbox/Experiments/ShadowsExperiment.h"
#include "Sandbox/Experiments/TessellationExperiment.h"
#include "Sandbox/Experiments/TriangleExperiment.h"

int main(int p_argc, char** p_argv)
{
#ifdef OPENSANDBOX_PORTABLE
    extern bool UsePortableDirectory();
    if (!UsePortableDirectory())
    {
        return 1;
    }
#endif
	OpenSandbox::Core::Sandbox sandbox({ .Title = "OpenSandbox" });

	sandbox.RegisterExperiment<Sandbox::Experiments::TriangleExperiment>("Triangle", "Vertex buffer, index buffer and vertex array. Edit the shaders while it runs, they reload when saved.");
	/*sandbox.RegisterExperiment<Sandbox::Experiments::ComputeExperiment>("Compute", "A compute shader writes into a texture, displayed with a fullscreen triangle.");
	sandbox.RegisterExperiment<Sandbox::Experiments::ShadowsExperiment>("Shadows", "Shadow mapping with a polygon offset instead of a bias in the shader. The clamp (OpenGL 4.6) limits it on steep slopes.");
	sandbox.RegisterExperiment<Sandbox::Experiments::DeferredExperiment>("Deferred", "The geometry pass fills a G-buffer (position, normal, albedo), the lighting pass reads it and adds the lights.");
	sandbox.RegisterExperiment<Sandbox::Experiments::DeferredReconstructionExperiment>("DeferredReconstruction", "Same as Deferred without the position target, the lighting pass rebuilds it from the depth.");
	sandbox.RegisterExperiment<Sandbox::Experiments::TessellationExperiment>("Tessellation", "64 quad patches subdivided on the GPU, with a level of detail based on the distance.");
	sandbox.RegisterExperiment<Sandbox::Experiments::IndirectDrawExperiment>("IndirectDraw", "A compute shader culls the objects and writes the draw commands, one multi draw indirect count call (OpenGL 4.6) draws them.");
	sandbox.RegisterExperiment<Sandbox::Experiments::ParticleExperiment>("Particles", "Particles moved by a compute shader in the fixed update, drawn as points straight from the storage buffer.");*/

	if (p_argc > 1)
	{
		sandbox.SelectExperiment(p_argv[1]);
	}

	sandbox.Run();

	return 0;
}
