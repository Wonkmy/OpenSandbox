#include "OpenSandbox/Context/Driver.h"

#include <stdexcept>

#include <glad/glad.h>

#include "OpenSandbox/Data/DrawElementsIndirectCommand.h"
#include "OpenSandbox/Debug/Logger.h"

namespace
{
	std::string GetString(uint32_t p_parameter)
	{
		const GLubyte* result = glGetString(p_parameter);

		return result ? reinterpret_cast<const char*>(result) : std::string();
	}

	void GLAPIENTRY GLDebugMessageCallback(GLenum p_source, GLenum p_type, GLuint p_id, GLenum p_severity, GLsizei p_length, const GLchar* p_message, const void* p_userParam)
	{
		if (p_id == 131169 || p_id == 131185 || p_id == 131218 || p_id == 131204) return;

		std::string output;

		output += "OpenGL Debug Message:\n";
		output += "Debug message (" + std::to_string(p_id) + "): " + p_message + "\n";

		switch (p_source)
		{
		case GL_DEBUG_SOURCE_API:             output += "Source: API";             break;
		case GL_DEBUG_SOURCE_WINDOW_SYSTEM:   output += "Source: Window System";   break;
		case GL_DEBUG_SOURCE_SHADER_COMPILER: output += "Source: Shader Compiler"; break;
		case GL_DEBUG_SOURCE_THIRD_PARTY:     output += "Source: Third Party";     break;
		case GL_DEBUG_SOURCE_APPLICATION:     output += "Source: Application";     break;
		case GL_DEBUG_SOURCE_OTHER:           output += "Source: Other";           break;
		}

		output += "\n";

		switch (p_type)
		{
		case GL_DEBUG_TYPE_ERROR:               output += "Type: Error";               break;
		case GL_DEBUG_TYPE_DEPRECATED_BEHAVIOR: output += "Type: Deprecated Behaviour"; break;
		case GL_DEBUG_TYPE_UNDEFINED_BEHAVIOR:  output += "Type: Undefined Behaviour";  break;
		case GL_DEBUG_TYPE_PORTABILITY:         output += "Type: Portability";          break;
		case GL_DEBUG_TYPE_PERFORMANCE:         output += "Type: Performance";          break;
		case GL_DEBUG_TYPE_MARKER:              output += "Type: Marker";               break;
		case GL_DEBUG_TYPE_PUSH_GROUP:          output += "Type: Push Group";           break;
		case GL_DEBUG_TYPE_POP_GROUP:           output += "Type: Pop Group";            break;
		case GL_DEBUG_TYPE_OTHER:               output += "Type: Other";                break;
		}

		output += "\n";

		switch (p_severity)
		{
		case GL_DEBUG_SEVERITY_HIGH:         output += "Severity: High";         break;
		case GL_DEBUG_SEVERITY_MEDIUM:       output += "Severity: Medium";       break;
		case GL_DEBUG_SEVERITY_LOW:          output += "Severity: Low";          break;
		case GL_DEBUG_SEVERITY_NOTIFICATION: output += "Severity: Notification"; break;
		}

		switch (p_severity)
		{
		case GL_DEBUG_SEVERITY_HIGH: OPENSANDBOX_LOG_ERROR(output); break;
		case GL_DEBUG_SEVERITY_MEDIUM: OPENSANDBOX_LOG_WARNING(output); break;
		case GL_DEBUG_SEVERITY_LOW: OPENSANDBOX_LOG_INFO(output); break;
		case GL_DEBUG_SEVERITY_NOTIFICATION: OPENSANDBOX_LOG_INFO(output); break;
		}
	}
}

OpenSandbox::Context::Driver::Driver(const Settings::DriverSettings& p_driverSettings)
{
	if (!gladLoadGL())
	{
		throw std::runtime_error("Driver: GLAD failed to initialize");
	}

	if (p_driverSettings.DebugMode)
	{
		GLint contextFlags = 0;
		glGetIntegerv(GL_CONTEXT_FLAGS, &contextFlags);

		if (contextFlags & GL_CONTEXT_FLAG_DEBUG_BIT)
		{
			glEnable(GL_DEBUG_OUTPUT);
			glEnable(GL_DEBUG_OUTPUT_SYNCHRONOUS);
			glDebugMessageCallback(GLDebugMessageCallback, nullptr);
			glDebugMessageControl(GL_DEBUG_SOURCE_APPLICATION, GL_DEBUG_TYPE_PUSH_GROUP, GL_DONT_CARE, 0, nullptr, GL_FALSE);
			glDebugMessageControl(GL_DEBUG_SOURCE_APPLICATION, GL_DEBUG_TYPE_POP_GROUP, GL_DONT_CARE, 0, nullptr, GL_FALSE);
		}
		else
		{
			OPENSANDBOX_LOG_WARNING("Debug mode requested but the OpenGL context was not created with the debug flag");
		}
	}

	glEnable(GL_TEXTURE_CUBE_MAP_SEAMLESS);

	m_defaultPipelineState = p_driverSettings.DefaultPipelineState;
	SetPipelineState(m_defaultPipelineState, true);

	m_vendor = GetString(GL_VENDOR);
	m_renderer = GetString(GL_RENDERER);
	m_version = GetString(GL_VERSION);
	m_shadingLanguageVersion = GetString(GL_SHADING_LANGUAGE_VERSION);

	OPENSANDBOX_LOG_INFO("Graphics driver initialized:");
	OPENSANDBOX_LOG_INFO("\tVendor => " + m_vendor);
	OPENSANDBOX_LOG_INFO("\tRenderer => " + m_renderer);
	OPENSANDBOX_LOG_INFO("\tVersion => " + m_version);
	OPENSANDBOX_LOG_INFO("\tShading Language => " + m_shadingLanguageVersion);
}

void OpenSandbox::Context::Driver::OnFrameCompleted()
{
	m_drawStats = {};
	ResetPipelineState();
}

void OpenSandbox::Context::Driver::CountDraw(Settings::EPrimitiveMode mode, uint32_t count, uint32_t instances, bool indexed)
{
	using Mode = Settings::EPrimitiveMode;
	++m_drawStats.calls;
	++m_drawStats.batches;
	// 索引引用次数与网格实际顶点数分开记录。
	auto& total = indexed ? m_drawStats.indices : m_drawStats.vertices;
	total += uint64_t(count) * instances;
	uint64_t triangles = 0;
	switch (mode)
	{
	case Mode::TRIANGLES: triangles = count / 3; break;
	case Mode::TRIANGLE_STRIP:
	case Mode::TRIANGLE_FAN: triangles = count > 2 ? count - 2 : 0; break;
	case Mode::TRIANGLES_ADJACENCY: triangles = count / 6; break;
	case Mode::TRIANGLE_STRIP_ADJACENCY: triangles = count >= 6 ? count / 2 - 2 : 0; break;
	default: break;
	}
	m_drawStats.triangles += triangles * instances;
}

void OpenSandbox::Context::Driver::SetViewport(int32_t p_x, int32_t p_y, uint32_t p_width, uint32_t p_height)
{
	glViewport(static_cast<GLint>(p_x), static_cast<GLint>(p_y), static_cast<GLsizei>(p_width), static_cast<GLsizei>(p_height));
}

void OpenSandbox::Context::Driver::SetScissor(int32_t p_x, int32_t p_y, uint32_t p_width, uint32_t p_height)
{
	glScissor(static_cast<GLint>(p_x), static_cast<GLint>(p_y), static_cast<GLsizei>(p_width), static_cast<GLsizei>(p_height));
}

void OpenSandbox::Context::Driver::Clear(bool p_colorBuffer, bool p_depthBuffer, bool p_stencilBuffer, const glm::vec4& p_color)
{
	GLbitfield clearMask = 0;

	if (p_colorBuffer)
	{
		glClearColor(p_color.x, p_color.y, p_color.z, p_color.w);
		clearMask |= GL_COLOR_BUFFER_BIT;
	}

	if (p_depthBuffer)
	{
		clearMask |= GL_DEPTH_BUFFER_BIT;
	}

	if (p_stencilBuffer)
	{
		clearMask |= GL_STENCIL_BUFFER_BIT;
	}

	if (clearMask == 0)
	{
		return;
	}

	OpenSandbox::Data::PipelineState pipelineState = CreatePipelineState();

	if (p_stencilBuffer)
	{
		pipelineState.StencilWriteMask = 0xFFu;
	}

	pipelineState.ScissorTest = false;

	SetPipelineState(pipelineState);

	glClear(clearMask);
}

void OpenSandbox::Context::Driver::ReadPixels(uint32_t p_x, uint32_t p_y, uint32_t p_width, uint32_t p_height, Settings::EPixelDataFormat p_format, Settings::EPixelDataType p_type, void* p_data)
{
	glReadPixels(static_cast<GLint>(p_x), static_cast<GLint>(p_y), static_cast<GLsizei>(p_width), static_cast<GLsizei>(p_height), static_cast<GLenum>(p_format), static_cast<GLenum>(p_type), p_data);
}

void OpenSandbox::Context::Driver::Draw(OpenSandbox::Data::PipelineState p_pipelineState, const Buffers::VertexArray& p_vertexArray, Settings::EPrimitiveMode p_primitiveMode, uint32_t p_vertexCount, uint32_t p_instances)
{
	if (p_instances == 0)
	{
		return;
	}

	SetPipelineState(p_pipelineState);

	p_vertexArray.Bind();

	if (p_instances == 1)
	{
		glDrawArrays(static_cast<GLenum>(p_primitiveMode), 0, static_cast<GLsizei>(p_vertexCount));
	}
	else
	{
		glDrawArraysInstanced(static_cast<GLenum>(p_primitiveMode), 0, static_cast<GLsizei>(p_vertexCount), static_cast<GLsizei>(p_instances));
	}
	CountDraw(p_primitiveMode, p_vertexCount, p_instances, false);

	p_vertexArray.Unbind();
}

void OpenSandbox::Context::Driver::DrawIndexed(OpenSandbox::Data::PipelineState p_pipelineState, const Buffers::VertexArray& p_vertexArray, Settings::EPrimitiveMode p_primitiveMode, uint32_t p_indexCount, uint32_t p_instances, Settings::EDataType p_indexType)
{
	if (p_instances == 0)
	{
		return;
	}

	SetPipelineState(p_pipelineState);

	p_vertexArray.Bind();

	if (p_instances == 1)
	{
		glDrawElements(static_cast<GLenum>(p_primitiveMode), static_cast<GLsizei>(p_indexCount), static_cast<GLenum>(p_indexType), nullptr);
	}
	else
	{
		glDrawElementsInstanced(static_cast<GLenum>(p_primitiveMode), static_cast<GLsizei>(p_indexCount), static_cast<GLenum>(p_indexType), nullptr, static_cast<GLsizei>(p_instances));
	}
	CountDraw(p_primitiveMode, p_indexCount, p_instances, true);

	p_vertexArray.Unbind();
}

void OpenSandbox::Context::Driver::MultiDrawIndexedIndirect(OpenSandbox::Data::PipelineState p_pipelineState, const Buffers::VertexArray& p_vertexArray, Settings::EPrimitiveMode p_primitiveMode, const Buffers::Buffer& p_commandBuffer, uint32_t p_drawCount, Settings::EDataType p_indexType)
{
	if (p_drawCount == 0)
	{
		return;
	}

	SetPipelineState(p_pipelineState);

	p_vertexArray.Bind();

	glBindBuffer(GL_DRAW_INDIRECT_BUFFER, p_commandBuffer.GetID());
	glMultiDrawElementsIndirect(static_cast<GLenum>(p_primitiveMode), static_cast<GLenum>(p_indexType), nullptr, static_cast<GLsizei>(p_drawCount), sizeof(OpenSandbox::Data::DrawElementsIndirectCommand));
	++m_drawStats.calls;
	m_drawStats.batches += p_drawCount;
	m_drawStats.indirect = true;
	glBindBuffer(GL_DRAW_INDIRECT_BUFFER, 0);

	p_vertexArray.Unbind();
}

void OpenSandbox::Context::Driver::MultiDrawIndexedIndirectCount(OpenSandbox::Data::PipelineState p_pipelineState, const Buffers::VertexArray& p_vertexArray, Settings::EPrimitiveMode p_primitiveMode, const Buffers::Buffer& p_commandBuffer, const Buffers::Buffer& p_countBuffer, uint32_t p_maxDrawCount, Settings::EDataType p_indexType)
{
	if (p_maxDrawCount == 0)
	{
		return;
	}

	SetPipelineState(p_pipelineState);

	p_vertexArray.Bind();

	glBindBuffer(GL_DRAW_INDIRECT_BUFFER, p_commandBuffer.GetID());
	glBindBuffer(GL_PARAMETER_BUFFER, p_countBuffer.GetID());
	glMultiDrawElementsIndirectCount(static_cast<GLenum>(p_primitiveMode), static_cast<GLenum>(p_indexType), nullptr, 0, static_cast<GLsizei>(p_maxDrawCount), sizeof(OpenSandbox::Data::DrawElementsIndirectCommand));
	// 实际批次数由 GPU 决定，避免同步回读命令缓冲。
	++m_drawStats.calls;
	m_drawStats.indirect = true;
	m_drawStats.unknownBatches = true;
	glBindBuffer(GL_PARAMETER_BUFFER, 0);
	glBindBuffer(GL_DRAW_INDIRECT_BUFFER, 0);

	p_vertexArray.Unbind();
}

void OpenSandbox::Context::Driver::DispatchCompute(uint32_t p_groupCountX, uint32_t p_groupCountY, uint32_t p_groupCountZ)
{
	glDispatchCompute(static_cast<GLuint>(p_groupCountX), static_cast<GLuint>(p_groupCountY), static_cast<GLuint>(p_groupCountZ));
}

void OpenSandbox::Context::Driver::SetMemoryBarrier(Settings::EMemoryBarrier p_barrier)
{
	glMemoryBarrier(static_cast<GLenum>(p_barrier));
}

void OpenSandbox::Context::Driver::SetClipDepth(Settings::EClipDepth p_clipDepth)
{
	glClipControl(GL_LOWER_LEFT, static_cast<GLenum>(p_clipDepth));
}

void OpenSandbox::Context::Driver::SetPointSize(float p_size)
{
	glPointSize(p_size);
}

void OpenSandbox::Context::Driver::SetProgramPointSize(bool p_enable)
{
	if (p_enable)
	{
		glEnable(GL_PROGRAM_POINT_SIZE);
	}
	else
	{
		glDisable(GL_PROGRAM_POINT_SIZE);
	}
}

void OpenSandbox::Context::Driver::SetPatchVertices(uint32_t p_count)
{
	glPatchParameteri(GL_PATCH_VERTICES, static_cast<GLint>(p_count));
}

void OpenSandbox::Context::Driver::PushDebugGroup(std::string_view p_name)
{
	glPushDebugGroup(GL_DEBUG_SOURCE_APPLICATION, 0, static_cast<GLsizei>(p_name.size()), p_name.data());
}

void OpenSandbox::Context::Driver::PopDebugGroup()
{
	glPopDebugGroup();
}

OpenSandbox::Data::PipelineState OpenSandbox::Context::Driver::CreatePipelineState() const
{
	return m_defaultPipelineState;
}

std::string_view OpenSandbox::Context::Driver::GetVendor() const
{
	return m_vendor;
}

std::string_view OpenSandbox::Context::Driver::GetRenderer() const
{
	return m_renderer;
}

std::string_view OpenSandbox::Context::Driver::GetVersion() const
{
	return m_version;
}

std::string_view OpenSandbox::Context::Driver::GetShadingLanguageVersion() const
{
	return m_shadingLanguageVersion;
}

float OpenSandbox::Context::Driver::GetMaxAnisotropy() const
{
	GLfloat result = 1.0f;
	glGetFloatv(GL_MAX_TEXTURE_MAX_ANISOTROPY, &result);

	return result;
}

void OpenSandbox::Context::Driver::ResetPipelineState()
{
	SetPipelineState(m_defaultPipelineState);
}

void OpenSandbox::Context::Driver::SetPipelineState(OpenSandbox::Data::PipelineState p_state, bool p_force)
{
	if (!p_force && p_state == m_pipelineState)
	{
		return;
	}

	const OpenSandbox::Data::PipelineState& incoming = p_state;
	const OpenSandbox::Data::PipelineState& current = m_pipelineState;

	if (p_force || incoming.RasterizationMode != current.RasterizationMode)
	{
		SetRasterizationMode(incoming.RasterizationMode);
	}

	if (p_force || incoming.LineWidth != current.LineWidth)
	{
		SetRasterizationLineWidth(incoming.LineWidth);
	}

	if (p_force || incoming.PolygonOffsetFactor != current.PolygonOffsetFactor || incoming.PolygonOffsetUnits != current.PolygonOffsetUnits || incoming.PolygonOffsetClamp != current.PolygonOffsetClamp)
	{
		SetPolygonOffset(incoming.PolygonOffsetFactor, incoming.PolygonOffsetUnits, incoming.PolygonOffsetClamp);
	}

	if (p_force || incoming.ColorWritingMask != current.ColorWritingMask)
	{
		SetColorWriting(incoming.ColorWritingMask.R, incoming.ColorWritingMask.G, incoming.ColorWritingMask.B, incoming.ColorWritingMask.A);
	}

	if (p_force || incoming.DepthWriting != current.DepthWriting)
	{
		SetDepthWriting(incoming.DepthWriting);
	}

	if (p_force || incoming.Blending != current.Blending)
	{
		SetCapability(Settings::ERenderingCapability::BLEND, incoming.Blending);
	}

	if (p_force || incoming.Culling != current.Culling)
	{
		SetCapability(Settings::ERenderingCapability::CULL_FACE, incoming.Culling);
	}

	if (p_force || incoming.Dither != current.Dither)
	{
		SetCapability(Settings::ERenderingCapability::DITHER, incoming.Dither);
	}

	if (p_force || incoming.PolygonOffsetFill != current.PolygonOffsetFill)
	{
		SetCapability(Settings::ERenderingCapability::POLYGON_OFFSET_FILL, incoming.PolygonOffsetFill);
	}

	if (p_force || incoming.SampleAlphaToCoverage != current.SampleAlphaToCoverage)
	{
		SetCapability(Settings::ERenderingCapability::SAMPLE_ALPHA_TO_COVERAGE, incoming.SampleAlphaToCoverage);
	}

	if (p_force || incoming.DepthTest != current.DepthTest)
	{
		SetCapability(Settings::ERenderingCapability::DEPTH_TEST, incoming.DepthTest);
	}

	if (p_force || incoming.ScissorTest != current.ScissorTest)
	{
		SetCapability(Settings::ERenderingCapability::SCISSOR_TEST, incoming.ScissorTest);
	}

	if (p_force || incoming.StencilTest != current.StencilTest)
	{
		SetCapability(Settings::ERenderingCapability::STENCIL_TEST, incoming.StencilTest);
	}

	if (p_force || incoming.MultiSample != current.MultiSample)
	{
		SetCapability(Settings::ERenderingCapability::MULTISAMPLE, incoming.MultiSample);
	}

	if (p_force || incoming.StencilFuncOp != current.StencilFuncOp || incoming.StencilFuncRef != current.StencilFuncRef || incoming.StencilFuncMask != current.StencilFuncMask)
	{
		SetStencilAlgorithm(incoming.StencilFuncOp, incoming.StencilFuncRef, incoming.StencilFuncMask);
	}

	if (p_force || incoming.StencilWriteMask != current.StencilWriteMask)
	{
		SetStencilMask(incoming.StencilWriteMask);
	}

	if (p_force || incoming.StencilOpFail != current.StencilOpFail || incoming.DepthOpFail != current.DepthOpFail || incoming.BothOpPass != current.BothOpPass)
	{
		SetStencilOperations(incoming.StencilOpFail, incoming.DepthOpFail, incoming.BothOpPass);
	}

	if (p_force || incoming.BlendingEquation != current.BlendingEquation)
	{
		SetBlendingEquation(incoming.BlendingEquation);
	}

	if (p_force || incoming.BlendingSrcFactor != current.BlendingSrcFactor || incoming.BlendingDestFactor != current.BlendingDestFactor)
	{
		SetBlendingFunction(incoming.BlendingSrcFactor, incoming.BlendingDestFactor);
	}

	if (p_force || incoming.DepthFunc != current.DepthFunc)
	{
		SetDepthAlgorithm(incoming.DepthFunc);
	}

	if (p_force || incoming.CullFace != current.CullFace)
	{
		SetCullFace(incoming.CullFace);
	}

	if (p_force || incoming.FrontFace != current.FrontFace)
	{
		SetFrontFace(incoming.FrontFace);
	}

	m_pipelineState = p_state;
}

void OpenSandbox::Context::Driver::SetRasterizationMode(OpenSandbox::Settings::ERasterizationMode p_mode)
{
	glPolygonMode(GL_FRONT_AND_BACK, static_cast<GLenum>(p_mode));
}

void OpenSandbox::Context::Driver::SetRasterizationLineWidth(float p_width)
{
	glLineWidth(p_width);
}

void OpenSandbox::Context::Driver::SetPolygonOffset(float p_factor, float p_units, float p_clamp)
{
	glPolygonOffsetClamp(p_factor, p_units, p_clamp);
}

void OpenSandbox::Context::Driver::SetCapability(OpenSandbox::Settings::ERenderingCapability p_capability, bool p_enable)
{
	(p_enable ? glEnable : glDisable)(static_cast<GLenum>(p_capability));
}

void OpenSandbox::Context::Driver::SetDepthAlgorithm(OpenSandbox::Settings::EComparisonAlgorithm p_algorithm)
{
	glDepthFunc(static_cast<GLenum>(p_algorithm));
}

void OpenSandbox::Context::Driver::SetDepthWriting(bool p_enable)
{
	glDepthMask(p_enable);
}

void OpenSandbox::Context::Driver::SetColorWriting(bool p_enableRed, bool p_enableGreen, bool p_enableBlue, bool p_enableAlpha)
{
	glColorMask(p_enableRed, p_enableGreen, p_enableBlue, p_enableAlpha);
}

void OpenSandbox::Context::Driver::SetStencilAlgorithm(OpenSandbox::Settings::EComparisonAlgorithm p_algorithm, int32_t p_reference, uint32_t p_mask)
{
	glStencilFunc(static_cast<GLenum>(p_algorithm), static_cast<GLint>(p_reference), static_cast<GLuint>(p_mask));
}

void OpenSandbox::Context::Driver::SetStencilMask(uint32_t p_mask)
{
	glStencilMask(static_cast<GLuint>(p_mask));
}

void OpenSandbox::Context::Driver::SetStencilOperations(OpenSandbox::Settings::EOperation p_stencilFail, OpenSandbox::Settings::EOperation p_depthFail, OpenSandbox::Settings::EOperation p_bothPass)
{
	glStencilOp(static_cast<GLenum>(p_stencilFail), static_cast<GLenum>(p_depthFail), static_cast<GLenum>(p_bothPass));
}

void OpenSandbox::Context::Driver::SetBlendingFunction(OpenSandbox::Settings::EBlendingFactor p_sourceFactor, OpenSandbox::Settings::EBlendingFactor p_destinationFactor)
{
	glBlendFunc(static_cast<GLenum>(p_sourceFactor), static_cast<GLenum>(p_destinationFactor));
}

void OpenSandbox::Context::Driver::SetBlendingEquation(OpenSandbox::Settings::EBlendingEquation p_equation)
{
	glBlendEquation(static_cast<GLenum>(p_equation));
}

void OpenSandbox::Context::Driver::SetCullFace(OpenSandbox::Settings::ECullFace p_cullFace)
{
	glCullFace(static_cast<GLenum>(p_cullFace));
}

void OpenSandbox::Context::Driver::SetFrontFace(OpenSandbox::Settings::EFrontFace p_frontFace)
{
	glFrontFace(static_cast<GLenum>(p_frontFace));
}
