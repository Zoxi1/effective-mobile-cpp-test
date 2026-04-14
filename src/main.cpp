#include <charconv>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

struct ListNode { // ListNode модифицировать нельзя
    ListNode* prev = nullptr;
    ListNode* next = nullptr;
    ListNode* rand = nullptr;
    std::string data;
};

namespace detail {

constexpr char kMagic[] = {'R', 'L', 'I', 'S', 'T', '0', '1'};
constexpr std::size_t kMagicSize = sizeof(kMagic);

std::string_view Trim(std::string_view value) {
    std::size_t begin = 0;
    std::size_t end = value.size();

    while (begin < end && std::isspace(static_cast<unsigned char>(value[begin])) != 0) {
        ++begin;
    }
    while (end > begin && std::isspace(static_cast<unsigned char>(value[end - 1])) != 0) {
        --end;
    }

    return value.substr(begin, end - begin);
}

bool ParseInt64(std::string_view text, std::int64_t& result) {
    text = Trim(text);
    if (text.empty()) {
        return false;
    }

    const char* begin = text.data();
    const char* end = text.data() + text.size();
    auto [ptr, ec] = std::from_chars(begin, end, result);
    return ec == std::errc{} && ptr == end;
}

void WriteU32LE(std::ostream& out, std::uint32_t value) {
    unsigned char bytes[4] = {
        static_cast<unsigned char>(value & 0xFFu),
        static_cast<unsigned char>((value >> 8u) & 0xFFu),
        static_cast<unsigned char>((value >> 16u) & 0xFFu),
        static_cast<unsigned char>((value >> 24u) & 0xFFu)
    };
    out.write(reinterpret_cast<const char*>(bytes), sizeof(bytes));
    if (!out) {
        throw std::runtime_error("Не удалось записать uint32_t в бинарный файл.");
    }
}

void WriteU64LE(std::ostream& out, std::uint64_t value) {
    unsigned char bytes[8]{};
    for (int i = 0; i < 8; ++i) {
        bytes[i] = static_cast<unsigned char>((value >> (8 * i)) & 0xFFu);
    }

    out.write(reinterpret_cast<const char*>(bytes), sizeof(bytes));
    if (!out) {
        throw std::runtime_error("Не удалось записать uint64_t в бинарный файл.");
    }
}

void WriteI64LE(std::ostream& out, std::int64_t value) {
    WriteU64LE(out, static_cast<std::uint64_t>(value));
}

std::uint32_t ReadU32LE(std::istream& in) {
    unsigned char bytes[4]{};
    in.read(reinterpret_cast<char*>(bytes), sizeof(bytes));
    if (!in) {
        throw std::runtime_error("Не удалось прочитать uint32_t из бинарного файла.");
    }

    return static_cast<std::uint32_t>(bytes[0]) |
           (static_cast<std::uint32_t>(bytes[1]) << 8u) |
           (static_cast<std::uint32_t>(bytes[2]) << 16u) |
           (static_cast<std::uint32_t>(bytes[3]) << 24u);
}

std::uint64_t ReadU64LE(std::istream& in) {
    unsigned char bytes[8]{};
    in.read(reinterpret_cast<char*>(bytes), sizeof(bytes));
    if (!in) {
        throw std::runtime_error("Не удалось прочитать uint64_t из бинарного файла.");
    }

    std::uint64_t result = 0;
    for (int i = 0; i < 8; ++i) {
        result |= (static_cast<std::uint64_t>(bytes[i]) << (8 * i));
    }
    return result;
}

std::int64_t ReadI64LE(std::istream& in) {
    return static_cast<std::int64_t>(ReadU64LE(in));
}

} // namespace detail

class RandomList {
public:
    RandomList() = default;
    ~RandomList() {
        Clear();
    }

    RandomList(const RandomList&) = delete;
    RandomList& operator=(const RandomList&) = delete;
    RandomList(RandomList&&) = delete;
    RandomList& operator=(RandomList&&) = delete;

    bool LoadFromText(const std::string& inputPath, std::string& errorMessage) {
        try {
            Clear();

            std::ifstream input(inputPath, std::ios::binary);
            if (!input.is_open()) {
                errorMessage = "Не удалось открыть входной файл: " + inputPath;
                return false;
            }

            std::vector<ListNode*> nodes;
            std::vector<std::int64_t> randIndices;
            std::string line;
            bool isFirstLine = true;
            std::size_t lineNumber = 0;

            while (std::getline(input, line)) {
                ++lineNumber;

                if (!line.empty() && line.back() == '\r') {
                    line.pop_back();
                }

                if (isFirstLine && line.size() >= 3 &&
                    static_cast<unsigned char>(line[0]) == 0xEF &&
                    static_cast<unsigned char>(line[1]) == 0xBB &&
                    static_cast<unsigned char>(line[2]) == 0xBF) {
                    line.erase(0, 3);
                }
                isFirstLine = false;

                const std::size_t separatorPos = line.rfind(';');
                if (separatorPos == std::string::npos) {
                    errorMessage = "Строка " + std::to_string(lineNumber) +
                                   " не содержит разделитель ';'.";
                    Clear();
                    return false;
                }

                const std::string data = line.substr(0, separatorPos);
                const std::string_view randText(line.data() + separatorPos + 1,
                                                line.size() - separatorPos - 1);

                std::int64_t randIndex = -1;
                if (!detail::ParseInt64(randText, randIndex)) {
                    errorMessage = "Некорректный rand_index в строке " +
                                   std::to_string(lineNumber) + ".";
                    Clear();
                    return false;
                }

                ListNode* node = new ListNode();
                node->data = data;
                AppendNode(node);
                nodes.push_back(node);
                randIndices.push_back(randIndex);
            }

            if (!input.eof() && input.fail()) {
                errorMessage = "Ошибка чтения входного файла: " + inputPath;
                Clear();
                return false;
            }

            if (nodes.size() > static_cast<std::size_t>(std::numeric_limits<std::int32_t>::max())) {
                errorMessage = "Слишком большое количество узлов для текущей реализации.";
                Clear();
                return false;
            }

            for (std::size_t i = 0; i < nodes.size(); ++i) {
                const std::int64_t index = randIndices[i];
                if (index == -1) {
                    nodes[i]->rand = nullptr;
                    continue;
                }

                if (index < 0 || index >= static_cast<std::int64_t>(nodes.size())) {
                    errorMessage = "rand_index вне диапазона в строке " +
                                   std::to_string(i + 1) + ".";
                    Clear();
                    return false;
                }

                nodes[i]->rand = nodes[static_cast<std::size_t>(index)];
            }

            return true;
        } catch (const std::bad_alloc&) {
            errorMessage = "Недостаточно памяти при построении списка.";
            Clear();
            return false;
        } catch (const std::exception& ex) {
            errorMessage = ex.what();
            Clear();
            return false;
        }
    }

    bool Serialize(const std::string& outputPath, std::string& errorMessage) const {
        try {
            std::ofstream output(outputPath, std::ios::binary);
            if (!output.is_open()) {
                errorMessage = "Не удалось открыть выходной файл: " + outputPath;
                return false;
            }

            output.write(detail::kMagic, static_cast<std::streamsize>(detail::kMagicSize));
            if (!output) {
                throw std::runtime_error("Не удалось записать заголовок бинарного файла.");
            }

            detail::WriteU64LE(output, static_cast<std::uint64_t>(count_));

            std::unordered_map<const ListNode*, std::uint32_t> indexByNode;
            indexByNode.reserve(count_ == 0 ? 1 : count_);

            std::uint32_t index = 0;
            for (ListNode* current = head_; current != nullptr; current = current->next, ++index) {
                indexByNode.emplace(current, index);
            }

            for (ListNode* current = head_; current != nullptr; current = current->next) {
                const auto dataSize = static_cast<std::uint32_t>(current->data.size());
                detail::WriteU32LE(output, dataSize);

                if (dataSize > 0) {
                    output.write(current->data.data(), static_cast<std::streamsize>(dataSize));
                    if (!output) {
                        throw std::runtime_error("Не удалось записать строковые данные в бинарный файл.");
                    }
                }

                std::int64_t randIndex = -1;
                if (current->rand != nullptr) {
                    const auto it = indexByNode.find(current->rand);
                    if (it == indexByNode.end()) {
                        throw std::runtime_error("Обнаружен rand, указывающий не на узел этого списка.");
                    }
                    randIndex = static_cast<std::int64_t>(it->second);
                }

                detail::WriteI64LE(output, randIndex);
            }

            return true;
        } catch (const std::bad_alloc&) {
            errorMessage = "Недостаточно памяти при сериализации списка.";
            return false;
        } catch (const std::exception& ex) {
            errorMessage = ex.what();
            return false;
        }
    }

    bool Deserialize(const std::string& inputPath, std::string& errorMessage) {
        try {
            Clear();

            std::ifstream input(inputPath, std::ios::binary);
            if (!input.is_open()) {
                errorMessage = "Не удалось открыть бинарный файл: " + inputPath;
                return false;
            }

            char magic[detail::kMagicSize]{};
            input.read(magic, static_cast<std::streamsize>(detail::kMagicSize));
            if (!input) {
                errorMessage = "Не удалось прочитать заголовок бинарного файла.";
                Clear();
                return false;
            }

            for (std::size_t i = 0; i < detail::kMagicSize; ++i) {
                if (magic[i] != detail::kMagic[i]) {
                    errorMessage = "Некорректный формат бинарного файла (magic mismatch).";
                    Clear();
                    return false;
                }
            }

            const std::uint64_t nodeCount64 = detail::ReadU64LE(input);
            if (nodeCount64 > static_cast<std::uint64_t>(std::numeric_limits<std::size_t>::max())) {
                errorMessage = "Количество узлов в файле слишком велико.";
                Clear();
                return false;
            }

            const std::size_t nodeCount = static_cast<std::size_t>(nodeCount64);
            std::vector<ListNode*> nodes;
            std::vector<std::int64_t> randIndices;
            nodes.reserve(nodeCount);
            randIndices.reserve(nodeCount);

            for (std::size_t i = 0; i < nodeCount; ++i) {
                const std::uint32_t dataSize = detail::ReadU32LE(input);

                std::string data(dataSize, '\0');
                if (dataSize > 0) {
                    input.read(data.data(), static_cast<std::streamsize>(dataSize));
                    if (!input) {
                        throw std::runtime_error("Не удалось прочитать строковые данные из бинарного файла.");
                    }
                }

                const std::int64_t randIndex = detail::ReadI64LE(input);

                ListNode* node = new ListNode();
                node->data = std::move(data);
                AppendNode(node);
                nodes.push_back(node);
                randIndices.push_back(randIndex);
            }

            for (std::size_t i = 0; i < nodeCount; ++i) {
                const std::int64_t index = randIndices[i];
                if (index == -1) {
                    nodes[i]->rand = nullptr;
                    continue;
                }

                if (index < 0 || index >= static_cast<std::int64_t>(nodeCount)) {
                    errorMessage = "Некорректный rand_index в бинарном файле для узла " +
                                   std::to_string(i) + ".";
                    Clear();
                    return false;
                }

                nodes[i]->rand = nodes[static_cast<std::size_t>(index)];
            }

            return true;
        } catch (const std::bad_alloc&) {
            errorMessage = "Недостаточно памяти при десериализации списка.";
            Clear();
            return false;
        } catch (const std::exception& ex) {
            errorMessage = ex.what();
            Clear();
            return false;
        }
    }

    std::size_t Size() const noexcept {
        return count_;
    }

private:
    void AppendNode(ListNode* node) {
        if (node == nullptr) {
            return;
        }

        node->prev = tail_;
        node->next = nullptr;
        node->rand = nullptr;

        if (tail_ != nullptr) {
            tail_->next = node;
        } else {
            head_ = node;
        }

        tail_ = node;
        ++count_;
    }

    void Clear() noexcept {
        ListNode* current = head_;
        while (current != nullptr) {
            ListNode* next = current->next;
            delete current;
            current = next;
        }

        head_ = nullptr;
        tail_ = nullptr;
        count_ = 0;
    }

private:
    ListNode* head_ = nullptr;
    ListNode* tail_ = nullptr;
    std::size_t count_ = 0;
};

int main(int argc, char* argv[]) {
    const std::string inputPath = (argc > 1) ? argv[1] : "inlet.in";
    const std::string outputPath = (argc > 2) ? argv[2] : "outlet.out";

    RandomList list;
    std::string errorMessage;

    if (!list.LoadFromText(inputPath, errorMessage)) {
        std::cerr << "Ошибка при чтении текстового описания: " << errorMessage << '\n';
        return 1;
    }

    if (!list.Serialize(outputPath, errorMessage)) {
        std::cerr << "Ошибка при сериализации: " << errorMessage << '\n';
        return 2;
    }

    std::cout << "Готово. Узлов сериализовано: " << list.Size()
              << ". Результат записан в файл '" << outputPath << "'.\n";

    return 0;
}
