#include "motion/Glove.hpp"

#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>

#include "motion/Json.hpp"

namespace motion {
namespace {

constexpr float joint_angles[5][3] = {
	{10.0f, 20.0f, 45.0f}, {62.0f, 78.0f, 45.0f}, {62.0f, 80.0f, 45.0f},
	{62.0f, 80.0f, 45.0f}, {62.0f, 78.0f, 45.0f},
};

const glm::vec3 tube_center{0.024f, 0.002f, 0.082f};

std::vector<char> read_file(const std::filesystem::path &file)
{
	std::ifstream in{file, std::ios::binary};
	return {std::istreambuf_iterator<char>{in}, {}};
}

struct Reader
{
	const Json &json;
	const char *bin;
	size_t bin_size;

	const char *at(int accessor, size_t element, size_t element_size, size_t &count) const
	{
		const auto &a = json["accessors"][accessor];
		const auto &view = json["bufferViews"][a["bufferView"].integer()];
		const size_t base = (view.has("byteOffset") ? view["byteOffset"].integer() : 0) +
							(a.has("byteOffset") ? a["byteOffset"].integer() : 0);
		const size_t stride =
			view.has("byteStride") ? view["byteStride"].integer() : element_size;
		count = a["count"].integer();
		if(element >= count || base + stride * element + element_size > bin_size) {
			throw std::runtime_error("glb: data out of range");
		}
		return bin + base + stride * element;
	}

	template <typename T> std::vector<T> read(int accessor) const
	{
		size_t count = 0;
		at(accessor, 0, sizeof(T), count);
		std::vector<T> out(count);
		for(size_t i = 0; i < count; ++i) {
			std::memcpy(&out[i], at(accessor, i, sizeof(T), count), sizeof(T));
		}
		return out;
	}
};

} // namespace

std::filesystem::path Glove::find_model(bool left)
{
	const char *local = std::getenv("LOCALAPPDATA");
	if(!local) {
		return {};
	}
	const auto raw = read_file(std::filesystem::path{local} / "openvr" / "openvrpaths.vrpath");
	try {
		const auto json = Json::parse({raw.data(), raw.size()});
		for(const auto &runtime : json["runtime"].array) {
			const std::u8string path{runtime.string.begin(), runtime.string.end()};
			const auto file = std::filesystem::path{path} / "resources" / "rendermodels" /
							  "vr_glove" /
							  (left ? "vr_glove_left_model_slim.glb" : "vr_glove_right_model_slim.glb");
			if(std::filesystem::exists(file)) {
				return file;
			}
		}
	} catch(const std::exception &) {
	}
	return {};
}

bool Glove::load(const std::filesystem::path &file, bool left, std::string &error)
{
	try {
		const auto data = read_file(file);
		uint32_t json_size = 0, bin_size = 0;
		if(data.size() < 28 || std::memcmp(data.data(), "glTF", 4) != 0) {
			throw std::runtime_error("glb: bad header");
		}
		std::memcpy(&json_size, data.data() + 12, 4);
		if((size_t)json_size + 28 > data.size()) {
			throw std::runtime_error("glb: truncated");
		}
		std::memcpy(&bin_size, data.data() + 20 + json_size, 4);
		if((size_t)json_size + 28 + bin_size > data.size()) {
			throw std::runtime_error("glb: truncated");
		}
		const auto json = Json::parse({data.data() + 20, json_size});
		const Reader reader{json, data.data() + 28 + json_size, bin_size};

		m_left = left;
		m_nodes.assign(json["nodes"].array.size(), {});
		static const char *names[5] = {"thumb", "index", "middle", "ring", "pinky"};
		for(size_t i = 0; i < m_nodes.size(); ++i) {
			const auto &n = json["nodes"][i];
			auto &node = m_nodes[i];
			if(n.has("translation")) {
				const auto &t = n["translation"];
				node.translation = {t[0].number, t[1].number, t[2].number};
			}
			if(n.has("rotation")) {
				const auto &r = n["rotation"];
				node.rotation = glm::quat{(float)r[3].number, (float)r[0].number,
										  (float)r[1].number, (float)r[2].number};
			}
			if(n.has("children")) {
				for(const auto &child : n["children"].array) {
					m_nodes.at(child.integer()).parent = (int)i;
				}
			}
			const auto name = n.has("name") ? n["name"].string : std::string{};
			for(int f = 0; f < 5; ++f) {
				for(int j = 0; j < 3; ++j) {
					const auto prefix =
						std::string{"finger_"} + names[f] + "_" + std::to_string(j) + "_";
					if(name.starts_with(prefix)) {
						node.finger = f;
						node.joint = j;
					}
				}
			}
		}

		const auto &skin = json["skins"][0];
		m_joints.clear();
		for(const auto &joint : skin["joints"].array) {
			m_joints.push_back(joint.integer());
		}
		m_inverse_bind = reader.read<glm::mat4>(skin["inverseBindMatrices"].integer());

		const auto &primitive = json["meshes"][0]["primitives"][0];
		const auto &attributes = primitive["attributes"];
		m_positions = reader.read<glm::vec3>(attributes["POSITION"].integer());
		m_normals = reader.read<glm::vec3>(attributes["NORMAL"].integer());
		m_vertex_joints =
			reader.read<std::array<uint16_t, 4>>(attributes["JOINTS_0"].integer());
		m_weights = reader.read<glm::vec4>(attributes["WEIGHTS_0"].integer());
		for(auto &w : m_weights) {
			const float sum = w.x + w.y + w.z + w.w;
			w = sum > 0.0f ? w / sum : glm::vec4{1.0f, 0.0f, 0.0f, 0.0f};
		}
		const auto indices = reader.read<uint16_t>(primitive["indices"].integer());
		m_indices.assign(indices.begin(), indices.end());

		const auto size = m_positions.size();
		if(m_normals.size() != size || m_vertex_joints.size() != size ||
		   m_weights.size() != size || m_inverse_bind.size() != m_joints.size()) {
			throw std::runtime_error("glb: attribute size mismatch");
		}
		for(const auto &joints : m_vertex_joints) {
			for(const auto joint : joints) {
				if(joint >= m_joints.size()) {
					throw std::runtime_error("glb: joint out of range");
				}
			}
		}
		for(const auto index : m_indices) {
			if((size_t)index >= size) {
				throw std::runtime_error("glb: index out of range");
			}
		}
		for(size_t i = 0; i < m_nodes.size(); ++i) {
			if(m_nodes[i].parent >= (int)i) {
				throw std::runtime_error("glb: unexpected node order");
			}
		}
		pose({});
		return true;
	} catch(const std::exception &e) {
		error = e.what();
		m_indices.clear();
		return false;
	}
}

glm::vec3 Glove::joint_position(size_t node) const
{
	return glm::vec3{m_world.at(node)[3]};
}

glm::vec3 Glove::to_output(const glm::vec3 &v) const
{
	const auto p = v - tube_center * glm::vec3{m_left ? -1.0f : 1.0f, 1.0f, 1.0f};
	return glm::vec3{p.y, -p.x, -p.z} * 100.0f;
}

glm::vec3 Glove::pinch() const
{
	glm::vec3 sum{};
	int count = 0;
	for(size_t i = 0; i < m_nodes.size() && i < m_world.size(); ++i) {
		if((m_nodes[i].finger == 0 || m_nodes[i].finger == 1) && m_nodes[i].joint == 2) {
			sum += to_output(joint_position(i));
			++count;
		}
	}
	return count ? sum / (float)count : glm::vec3{};
}

void Glove::pose(const FingerPose &fingers)
{
	m_world.resize(m_nodes.size());
	for(size_t i = 0; i < m_nodes.size(); ++i) {
		const auto &node = m_nodes[i];
		auto rotation = node.rotation;
		if(node.finger >= 0) {
			const float angle = joint_angles[node.finger][node.joint] * fingers.curl[node.finger];
			rotation = rotation * glm::angleAxis(glm::radians(angle), glm::vec3{0.0f, 0.0f, 1.0f});
		}
		const auto local =
			glm::translate(glm::mat4{1.0f}, node.translation) * glm::mat4_cast(rotation);
		m_world[i] = node.parent >= 0 ? m_world[node.parent] * local : local;
	}

	std::vector<glm::mat4> skin(m_joints.size());
	for(size_t i = 0; i < skin.size(); ++i) {
		skin[i] = m_world[m_joints[i]] * m_inverse_bind[i];
	}

	const auto center = tube_center * glm::vec3{m_left ? -1.0f : 1.0f, 1.0f, 1.0f};
	const auto to_grip = [](const glm::vec3 &v) { return glm::vec3{-v.x, -v.z, -v.y}; };
	const auto to_ue = [](const glm::vec3 &v) { return glm::vec3{-v.z, v.x, v.y}; };

	m_out_positions.resize(m_positions.size());
	m_out_normals.resize(m_positions.size());
	for(size_t i = 0; i < m_positions.size(); ++i) {
		glm::vec4 position{0.0f};
		glm::vec3 normal{0.0f};
		for(int k = 0; k < 4; ++k) {
			const float weight = m_weights[i][k];
			if(weight <= 0.0f) {
				continue;
			}
			const auto &m = skin[m_vertex_joints[i][k]];
			position += m * glm::vec4{m_positions[i], 1.0f} * weight;
			normal += glm::mat3{m} * m_normals[i] * weight;
		}
		m_out_positions[i] = to_ue(to_grip(glm::vec3{position} - center)) * 100.0f;
		m_out_normals[i] = glm::normalize(to_ue(to_grip(normal)));
	}
}

} // namespace motion
