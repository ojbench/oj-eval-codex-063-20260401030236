#ifndef BPT_MEMORYRIVER_HPP
#define BPT_MEMORYRIVER_HPP

#include <fstream>
#include <string>

using std::string;
using std::fstream;
using std::ifstream;
using std::ofstream;

template<class T, int info_len = 2>
class MemoryRiver {
private:
    fstream file;
    string file_name;
    int sizeofT = sizeof(T);

    // Internal: offset (in bytes) where free list head is stored
    std::streamoff free_head_offset() const {
        return static_cast<std::streamoff>(info_len) * static_cast<std::streamoff>(sizeof(int));
    }

    void ensure_free_head_exists() {
        // Ensure the extra int for free list head exists; initialize to -1 if absent
        file.open(file_name, std::ios::in | std::ios::out | std::ios::binary);
        if (!file.is_open()) {
            // Try create file if not exists
            file.clear();
            file.open(file_name, std::ios::out | std::ios::binary);
            int zero = 0;
            for (int i = 0; i < info_len; ++i) file.write(reinterpret_cast<char *>(&zero), sizeof(int));
            file.close();
            file.open(file_name, std::ios::in | std::ios::out | std::ios::binary);
        }
        file.seekg(0, std::ios::end);
        std::streamoff endpos = file.tellg();
        if (endpos < free_head_offset() + static_cast<std::streamoff>(sizeof(int))) {
            // Initialize free head to -1 at the extended header position
            int minus_one = -1;
            file.clear();
            file.seekp(free_head_offset(), std::ios::beg);
            file.write(reinterpret_cast<char *>(&minus_one), sizeof(int));
            file.flush();
        }
        file.close();
    }

    int get_free_head() {
        ensure_free_head_exists();
        file.open(file_name, std::ios::in | std::ios::binary);
        int head = -1;
        file.seekg(free_head_offset(), std::ios::beg);
        file.read(reinterpret_cast<char *>(&head), sizeof(int));
        file.close();
        return head;
    }

    void set_free_head(int head) {
        ensure_free_head_exists();
        file.open(file_name, std::ios::in | std::ios::out | std::ios::binary);
        file.seekp(free_head_offset(), std::ios::beg);
        file.write(reinterpret_cast<char *>(&head), sizeof(int));
        file.flush();
        file.close();
    }

    std::streamoff data_region_start() const {
        return free_head_offset() + static_cast<std::streamoff>(sizeof(int));
    }

public:
    MemoryRiver() = default;

    MemoryRiver(const string& file_name) : file_name(file_name) {}

    void initialise(string FN = "") {
        if (FN != "") file_name = FN;
        file.open(file_name, std::ios::out | std::ios::binary);
        int tmp = 0;
        for (int i = 0; i < info_len; ++i)
            file.write(reinterpret_cast<char *>(&tmp), sizeof(int));
        // Initialize internal free list head to -1
        int minus_one = -1;
        file.write(reinterpret_cast<char *>(&minus_one), sizeof(int));
        file.close();
    }

    // 读出第n个int的值赋给tmp，1_base
    void get_info(int &tmp, int n) {
        if (n > info_len || n <= 0) return;
        file.open(file_name, std::ios::in | std::ios::binary);
        if (!file.is_open()) return;
        std::streamoff pos = static_cast<std::streamoff>(n - 1) * static_cast<std::streamoff>(sizeof(int));
        file.seekg(pos, std::ios::beg);
        file.read(reinterpret_cast<char *>(&tmp), sizeof(int));
        file.close();
    }

    // 将tmp写入第n个int的位置，1_base
    void write_info(int tmp, int n) {
        if (n > info_len || n <= 0) return;
        file.open(file_name, std::ios::in | std::ios::out | std::ios::binary);
        if (!file.is_open()) return;
        std::streamoff pos = static_cast<std::streamoff>(n - 1) * static_cast<std::streamoff>(sizeof(int));
        file.seekp(pos, std::ios::beg);
        file.write(reinterpret_cast<char *>(&tmp), sizeof(int));
        file.flush();
        file.close();
    }

    // 在文件合适位置写入类对象t，并返回写入的位置索引index
    // 位置索引意味着当输入正确的位置索引index，在以下三个函数中都能顺利的找到目标对象进行操作
    // 位置索引index可以取为对象写入的起始位置
    int write(T &t) {
        ensure_free_head_exists();
        // Try reuse space from free list
        int head = get_free_head();
        if (head != -1) {
            // Pop head
            int next = -1;
            file.open(file_name, std::ios::in | std::ios::out | std::ios::binary);
            file.seekg(static_cast<std::streamoff>(head), std::ios::beg);
            file.read(reinterpret_cast<char *>(&next), sizeof(int));
            // Write the object at this position
            file.seekp(static_cast<std::streamoff>(head), std::ios::beg);
            file.write(reinterpret_cast<char *>(&t), sizeof(T));
            file.flush();
            file.close();
            set_free_head(next);
            return head;
        }
        // Append at end
        file.open(file_name, std::ios::in | std::ios::out | std::ios::binary);
        // Find current end
        file.seekg(0, std::ios::end);
        std::streamoff endpos = file.tellg();
        if (endpos < data_region_start()) {
            endpos = data_region_start();
        }
        file.seekp(endpos, std::ios::beg);
        file.write(reinterpret_cast<char *>(&t), sizeof(T));
        file.flush();
        file.close();
        return static_cast<int>(endpos);
    }

    // 用t的值更新位置索引index对应的对象，保证调用的index都是由write函数产生
    void update(T &t, const int index) {
        file.open(file_name, std::ios::in | std::ios::out | std::ios::binary);
        if (!file.is_open()) return;
        file.seekp(static_cast<std::streamoff>(index), std::ios::beg);
        file.write(reinterpret_cast<char *>(&t), sizeof(T));
        file.flush();
        file.close();
    }

    // 读出位置索引index对应的T对象的值并赋值给t，保证调用的index都是由write函数产生
    void read(T &t, const int index) {
        file.open(file_name, std::ios::in | std::ios::binary);
        if (!file.is_open()) return;
        file.seekg(static_cast<std::streamoff>(index), std::ios::beg);
        file.read(reinterpret_cast<char *>(&t), sizeof(T));
        file.close();
    }

    // 删除位置索引index对应的对象(不涉及空间回收时，可忽略此函数)，保证调用的index都是由write函数产生
    void Delete(int index) {
        ensure_free_head_exists();
        int head = get_free_head();
        file.open(file_name, std::ios::in | std::ios::out | std::ios::binary);
        if (!file.is_open()) return;
        // Write current head into the freed block as next pointer
        file.seekp(static_cast<std::streamoff>(index), std::ios::beg);
        file.write(reinterpret_cast<char *>(&head), sizeof(int));
        file.flush();
        file.close();
        // Update head to this index
        set_free_head(index);
    }
};

#endif //BPT_MEMORYRIVER_HPP
