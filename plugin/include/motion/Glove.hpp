#pragma once

#include <array>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

#include "Math.hpp"

namespace motion {

struct FingerPose
{
	std::array<float, 5> curl{};
};

class Glove
{
  public:
	bool load(const std::filesystem::path &file, bool left, std::string &error);
	void pose(const FingerPose &fingers);

	const std::vector<glm::vec3> &positions() const
	{
		return m_out_positions;
	}
	const std::vector<glm::vec3> &normals() const
	{
		return m_out_normals;
	}
	const std::vector<int32_t> &indices() const
	{
		return m_indices;
	}
	glm::vec3 joint_position(size_t node) const;
	glm::vec3 pinch() const;

	static std::filesystem::path find_model(bool left);

  private:
	glm::vec3 to_output(const glm::vec3 &v) const;

	struct Node
	{
		int parent{-1};
		glm::vec3 translation{};
		glm::quat rotation{1.0f, 0.0f, 0.0f, 0.0f};
		int finger{-1};
		int joint{-1};
	};

	bool m_left{false};
	std::vector<Node> m_nodes;
	std::vector<glm::mat4> m_world;
	std::vector<int> m_joints;
	std::vector<glm::mat4> m_inverse_bind;
	std::vector<glm::vec3> m_positions, m_normals;
	std::vector<std::array<uint16_t, 4>> m_vertex_joints;
	std::vector<glm::vec4> m_weights;
	std::vector<int32_t> m_indices;
	std::vector<glm::vec3> m_out_positions, m_out_normals;
};

} // namespace motion
