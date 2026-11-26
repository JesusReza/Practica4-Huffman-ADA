#include <iostream>
#include <fstream>
#include <vector>
#include <queue>
#include <memory>
#include <cstdint>
#include <string>
#include <chrono>
#include <iomanip>

struct HuffmanNode {
    uint8_t character;
    uint64_t frequency;
    std::shared_ptr<HuffmanNode> left;
    std::shared_ptr<HuffmanNode> right;

    HuffmanNode(uint8_t ch, uint64_t freq)
        : character(ch), frequency(freq), left(nullptr), right(nullptr) {}

    HuffmanNode(std::shared_ptr<HuffmanNode> l, std::shared_ptr<HuffmanNode> r)
        : character(0), frequency(l->frequency + r->frequency), left(l), right(r) {}

    bool is_leaf() const {
        return left == nullptr && right == nullptr;
    }
};

struct NodeComparator {
    bool operator()(const std::shared_ptr<HuffmanNode>& a, const std::shared_ptr<HuffmanNode>& b) const {
        return a->frequency > b->frequency;
    }
};

class BitWriter {
private:
    std::vector<uint8_t> buffer;
    uint8_t current_byte = 0;
    int bit_count = 0;

public:
    void write_bit(int bit) {
        current_byte = (current_byte << 1) | (bit & 1);
        bit_count++;
        if (bit_count == 8) {
            buffer.push_back(current_byte);
            current_byte = 0;
            bit_count = 0;
        }
    }

    void write_byte(uint8_t byte) {
        for (int i = 7; i >= 0; --i) {
            write_bit((byte >> i) & 1);
        }
    }

    void flush() {
        if (bit_count > 0) {
            current_byte <<= (8 - bit_count);
            buffer.push_back(current_byte);
            current_byte = 0;
            bit_count = 0;
        }
    }

    const std::vector<uint8_t>& get_buffer() const {
        return buffer;
    }
};

class BitReader {
private:
    const std::vector<uint8_t>& buffer;
    size_t byte_pos = 0;
    int bit_pos = 7;

public:
    BitReader(const std::vector<uint8_t>& buf) : buffer(buf) {}

    int read_bit() {
        if (byte_pos >= buffer.size()) return -1;
        int bit = (buffer[byte_pos] >> bit_pos) & 1;
        bit_pos--;
        if (bit_pos < 0) {
            bit_pos = 7;
            byte_pos++;
        }
        return bit;
    }

    uint8_t read_byte() {
        uint8_t byte = 0;
        for (int i = 0; i < 8; ++i) {
            int bit = read_bit();
            if (bit == -1) break;
            byte = (byte << 1) | bit;
        }
        return byte;
    }
};

std::shared_ptr<HuffmanNode> build_huffman_tree(const std::vector<uint64_t>& frequencies) {
    std::priority_queue<std::shared_ptr<HuffmanNode>,
                        std::vector<std::shared_ptr<HuffmanNode>>,
                        NodeComparator> min_heap;

    for (int i = 0; i < 256; ++i) {
        if (frequencies[i] > 0) {
            min_heap.push(std::make_shared<HuffmanNode>(static_cast<uint8_t>(i), frequencies[i]));
        }
    }

    if (min_heap.empty()) return nullptr;

    if (min_heap.size() == 1) {
        auto single = min_heap.top();
        min_heap.pop();
        return std::make_shared<HuffmanNode>(single, nullptr);
    }

    while (min_heap.size() > 1) {
        auto left = min_heap.top(); min_heap.pop();
        auto right = min_heap.top(); min_heap.pop();
        auto parent = std::make_shared<HuffmanNode>(left, right);
        min_heap.push(parent);
    }
    return min_heap.top();
}

void generate_codes(const std::shared_ptr<HuffmanNode>& node, uint32_t code, int length,
                    std::vector<std::pair<uint32_t, int>>& codes) {
    if (!node) return;
    if (node->is_leaf()) {
        codes[node->character] = {code, length};
        return;
    }
    if (node->left) generate_codes(node->left, (code << 1), length + 1, codes);
    if (node->right) generate_codes(node->right, (code << 1) | 1, length + 1, codes);
}

void serialize_tree(const std::shared_ptr<HuffmanNode>& node, BitWriter& writer) {
    if (!node) return;
    if (node->is_leaf()) {
        writer.write_bit(1);
        writer.write_byte(node->character);
    } else {
        writer.write_bit(0);
        serialize_tree(node->left, writer);
        if (node->right) serialize_tree(node->right, writer);
    }
}

std::shared_ptr<HuffmanNode> deserialize_tree(BitReader& reader, bool single_symbol_mode) {
    int bit = reader.read_bit();
    if (bit == 1) {
        uint8_t ch = reader.read_byte();
        return std::make_shared<HuffmanNode>(ch, 0);
    } else if (bit == 0) {
        auto left = deserialize_tree(reader, false);
        auto right = single_symbol_mode ? nullptr : deserialize_tree(reader, false);
        return std::make_shared<HuffmanNode>(left, right);
    }
    return nullptr;
}

void compress_file(const std::string& input_path, const std::string& output_path) {
    std::ifstream in(input_path, std::ios::binary);
    std::vector<uint8_t> data((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    in.close();

    uint64_t original_size = data.size();
    std::vector<uint64_t> frequencies(256, 0);
    int unique_symbols = 0;
    for (uint8_t b : data) {
        if (frequencies[b] == 0) unique_symbols++;
        frequencies[b]++;
    }

    auto root = build_huffman_tree(frequencies);
    std::vector<std::pair<uint32_t, int>> codes(256, {0, 0});
    if (root) generate_codes(root, 0, 0, codes);

    BitWriter writer;
    if (root) serialize_tree(root, writer);

    for (uint8_t b : data) {
        uint32_t code = codes[b].first;
        int len = codes[b].second;
        for (int i = len - 1; i >= 0; --i) {
            writer.write_bit((code >> i) & 1);
        }
    }
    writer.flush();

    std::ofstream out(output_path, std::ios::binary);
    uint8_t single_flag = (unique_symbols == 1) ? 1 : 0;
    out.write(reinterpret_cast<const char*>(&original_size), sizeof(original_size));
    out.write(reinterpret_cast<const char*>(&single_flag), sizeof(single_flag));

    const auto& buf = writer.get_buffer();
    if (!buf.empty()) {
        out.write(reinterpret_cast<const char*>(buf.data()), buf.size());
    }
    out.close();
}

void decompress_file(const std::string& input_path, const std::string& output_path) {
    std::ifstream in(input_path, std::ios::binary);
    uint64_t original_size = 0;
    uint8_t single_flag = 0;
    in.read(reinterpret_cast<char*>(&original_size), sizeof(original_size));
    in.read(reinterpret_cast<char*>(&single_flag), sizeof(single_flag));

    std::vector<uint8_t> compressed_buf((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    in.close();

    std::vector<uint8_t> decoded;
    decoded.reserve(original_size);

    if (original_size > 0) {
        BitReader reader(compressed_buf);
        auto root = deserialize_tree(reader, single_flag == 1);

        while (decoded.size() < original_size) {
            auto curr = root;
            while (!curr->is_leaf()) {
                int bit = reader.read_bit();
                if (bit == 0) curr = curr->left;
                else curr = curr->right;
            }
            decoded.push_back(curr->character);
        }
    }

    std::ofstream out(output_path, std::ios::binary);
    if (!decoded.empty()) {
        out.write(reinterpret_cast<const char*>(decoded.data()), decoded.size());
    }
    out.close();
}

int main() {
    std::cout << "Compresor Huffman listo.\n";
    return 0;
}
