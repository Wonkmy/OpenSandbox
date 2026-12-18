#include "Sandbox/Experiments/TriangleExperiment.h"

#include <imgui.h>

#include <OpenSandbox/Profiling/GPU/GPUProfilerScope.h>

Sandbox::Experiments::TriangleExperiment::TriangleExperiment(const OpenSandbox::Core::SandboxContext& p_context) : AExperiment(p_context)
{
	// 定义顶点
	const std::array<TriangleVertex, 3> vertices =
	{
		TriangleVertex{ glm::vec3(-0.5f, -0.5f, 0.0f), glm::vec3(1.0f, 0.0f, 0.0f) },
		TriangleVertex{ glm::vec3(0.5f, -0.5f, 0.0f), glm::vec3(0.0f, 1.0f, 0.0f) },
		TriangleVertex{ glm::vec3(0.0f, 0.5f, 0.0f), glm::vec3(0.0f, 0.0f, 1.0f) }
	};
	// 定义索引
	const std::array<uint32_t, 3> indices = { 0, 1, 2 };

	// 分配顶点缓冲区和索引缓冲区，并上传数据
	m_vertexBuffer.Allocate(sizeof(vertices));
	m_vertexBuffer.Upload(vertices.data());

	m_indexBuffer.Allocate(sizeof(indices));
	m_indexBuffer.Upload(indices.data());

	// 设置顶点数组布局
	const std::array<OpenSandbox::Data::VertexAttribute, 2> layout =
	{
		OpenSandbox::Data::VertexAttribute{ OpenSandbox::Settings::EDataType::FLOAT, 3 },
		OpenSandbox::Data::VertexAttribute{ OpenSandbox::Settings::EDataType::FLOAT, 3 }
	};

	// 将顶点缓冲区和索引缓冲区与顶点数组关联起来
	m_vertexArray.SetLayout(layout, m_vertexBuffer, m_indexBuffer);

	// 拿到shader路径
	const std::string shadersPath = std::string(SANDBOX_SHADERS_PATH) + "Triangle/";

	// 加载顶点着色器和片段着色器
	m_shader.AddStage(OpenSandbox::Settings::EShaderType::VERTEX, shadersPath + "Triangle.vert");
	m_shader.AddStage(OpenSandbox::Settings::EShaderType::FRAGMENT, shadersPath + "Triangle.frag");
	// 编译shader
	m_shader.Compile();
	// 注册shader
	RegisterShader("Triangle", m_shader);
}

void Sandbox::Experiments::TriangleExperiment::OnUpdate(float p_deltaTime)
{
	m_time += p_deltaTime;
}

void Sandbox::Experiments::TriangleExperiment::OnRender()
{
	m_driver.Clear(true, true, true, m_clearColor);

	OpenSandbox::Profiling::GPUProfilerScope scope(m_gpuProfiler, "Triangle");

	if (m_shader.IsValid())
	{
		m_shader.SetUniform("u_Time", m_time);
		m_shader.SetUniform("u_AspectRatio", m_window.GetAspectRatio());

		OpenSandbox::Data::PipelineState pipelineState = m_driver.CreatePipelineState();
		pipelineState.Culling = false;

		m_shader.Bind();
		m_driver.DrawIndexed(pipelineState, m_vertexArray, OpenSandbox::Settings::EPrimitiveMode::TRIANGLES, 3);
		m_shader.Unbind();
	}
}

void Sandbox::Experiments::TriangleExperiment::OnRenderUI()
{
	ImGui::ColorEdit3("Clear color", &m_clearColor.x);
}
