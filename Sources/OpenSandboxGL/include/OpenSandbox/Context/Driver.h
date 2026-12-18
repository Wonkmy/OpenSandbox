#pragma once

#include <cstdint>
#include <string>
#include <string_view>

#include <glm/vec4.hpp>

#include "OpenSandbox/Buffers/Buffer.h"
#include "OpenSandbox/Buffers/VertexArray.h"
#include "OpenSandbox/Data/PipelineState.h"
#include "OpenSandbox/Settings/DriverSettings.h"
#include "OpenSandbox/Settings/EBlendingEquation.h"
#include "OpenSandbox/Settings/EBlendingFactor.h"
#include "OpenSandbox/Settings/EClipDepth.h"
#include "OpenSandbox/Settings/EComparisonAlgorithm.h"
#include "OpenSandbox/Settings/ECullFace.h"
#include "OpenSandbox/Settings/EDataType.h"
#include "OpenSandbox/Settings/EFrontFace.h"
#include "OpenSandbox/Settings/EMemoryBarrier.h"
#include "OpenSandbox/Settings/EOperation.h"
#include "OpenSandbox/Settings/EPixelDataFormat.h"
#include "OpenSandbox/Settings/EPixelDataType.h"
#include "OpenSandbox/Settings/EPrimitiveMode.h"
#include "OpenSandbox/Settings/ERasterizationMode.h"
#include "OpenSandbox/Settings/ERenderingCapability.h"

namespace OpenSandbox::Context
{
	class Driver
	{
	public:
		struct DrawStats
		{
			uint64_t calls = 0, batches = 0, triangles = 0;
			uint64_t vertices = 0, indices = 0;
			bool indirect = false, unknownBatches = false;
		};
		const DrawStats& GetDrawStats() const { return m_drawStats; }

		Driver(const Settings::DriverSettings& p_driverSettings);
		~Driver() = default;

		Driver(const Driver& p_other) = delete;
		Driver& operator=(const Driver& p_other) = delete;

		void OnFrameCompleted();

		void SetViewport(int32_t p_x, int32_t p_y, uint32_t p_width, uint32_t p_height);
		void SetScissor(int32_t p_x, int32_t p_y, uint32_t p_width, uint32_t p_height);
		void Clear(bool p_colorBuffer, bool p_depthBuffer, bool p_stencilBuffer, const glm::vec4& p_color = glm::vec4(0.0f));
		void ReadPixels(uint32_t p_x, uint32_t p_y, uint32_t p_width, uint32_t p_height, Settings::EPixelDataFormat p_format, Settings::EPixelDataType p_type, void* p_data);

		void Draw(Data::PipelineState p_pipelineState, const Buffers::VertexArray& p_vertexArray, Settings::EPrimitiveMode p_primitiveMode, uint32_t p_vertexCount, uint32_t p_instances = 1);
		void DrawIndexed(Data::PipelineState p_pipelineState, const Buffers::VertexArray& p_vertexArray, Settings::EPrimitiveMode p_primitiveMode, uint32_t p_indexCount, uint32_t p_instances = 1, Settings::EDataType p_indexType = Settings::EDataType::UNSIGNED_INT);

		void MultiDrawIndexedIndirect(Data::PipelineState p_pipelineState, const Buffers::VertexArray& p_vertexArray, Settings::EPrimitiveMode p_primitiveMode, const Buffers::Buffer& p_commandBuffer, uint32_t p_drawCount, Settings::EDataType p_indexType = Settings::EDataType::UNSIGNED_INT);
		void MultiDrawIndexedIndirectCount(Data::PipelineState p_pipelineState, const Buffers::VertexArray& p_vertexArray, Settings::EPrimitiveMode p_primitiveMode, const Buffers::Buffer& p_commandBuffer, const Buffers::Buffer& p_countBuffer, uint32_t p_maxDrawCount, Settings::EDataType p_indexType = Settings::EDataType::UNSIGNED_INT);

		void DispatchCompute(uint32_t p_groupCountX, uint32_t p_groupCountY, uint32_t p_groupCountZ);
		void SetMemoryBarrier(Settings::EMemoryBarrier p_barrier);

		void SetClipDepth(Settings::EClipDepth p_clipDepth);
		void SetPointSize(float p_size);
		void SetProgramPointSize(bool p_enable);
		void SetPatchVertices(uint32_t p_count);

		void PushDebugGroup(std::string_view p_name);
		void PopDebugGroup();

		Data::PipelineState CreatePipelineState() const;

		std::string_view GetVendor() const;
		std::string_view GetRenderer() const;
		std::string_view GetVersion() const;
		std::string_view GetShadingLanguageVersion() const;
		float GetMaxAnisotropy() const;

	private:
		DrawStats m_drawStats;
		void CountDraw(Settings::EPrimitiveMode mode, uint32_t count, uint32_t instances, bool indexed);
		void SetPipelineState(Data::PipelineState p_state, bool p_force = false);
		void ResetPipelineState();

		void SetRasterizationMode(Settings::ERasterizationMode p_mode);
		void SetRasterizationLineWidth(float p_width);
		void SetPolygonOffset(float p_factor, float p_units, float p_clamp);
		void SetCapability(Settings::ERenderingCapability p_capability, bool p_enable);
		void SetDepthAlgorithm(Settings::EComparisonAlgorithm p_algorithm);
		void SetDepthWriting(bool p_enable);
		void SetColorWriting(bool p_enableRed, bool p_enableGreen, bool p_enableBlue, bool p_enableAlpha);
		void SetStencilAlgorithm(Settings::EComparisonAlgorithm p_algorithm, int32_t p_reference, uint32_t p_mask);
		void SetStencilMask(uint32_t p_mask);
		void SetStencilOperations(Settings::EOperation p_stencilFail, Settings::EOperation p_depthFail, Settings::EOperation p_bothPass);
		void SetBlendingFunction(Settings::EBlendingFactor p_sourceFactor, Settings::EBlendingFactor p_destinationFactor);
		void SetBlendingEquation(Settings::EBlendingEquation p_equation);
		void SetCullFace(Settings::ECullFace p_cullFace);
		void SetFrontFace(Settings::EFrontFace p_frontFace);

	private:
		Data::PipelineState m_pipelineState;
		Data::PipelineState m_defaultPipelineState;
		std::string m_vendor;
		std::string m_renderer;
		std::string m_version;
		std::string m_shadingLanguageVersion;
	};
}
