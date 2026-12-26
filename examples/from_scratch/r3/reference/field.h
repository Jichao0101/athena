#pragma once
#include <any>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace athena {

// [手写 01] 从 Field<T>、Write 写到 put。字段绑定保留类型，写入队列统一持有值。
template<class T>
struct Field { std::string name; };

struct Write {
    std::string key;
    std::any value;
};

template<class T>
Write put(const Field<T>& field, T value) {
    return {field.name, std::move(value)};
}

using Writes = std::vector<Write>;
using Names = std::set<std::string>;
using Versions = std::map<std::string, std::size_t>;

} // namespace athena
