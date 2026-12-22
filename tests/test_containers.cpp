#include <cstdlib>
#include <map>
#include <memory>
#include <string>
#include <thread>

#include "test.h"
#include "tgf/core/flat_hash_map.h"
#include "tgf/core/handle_map.h"
#include "tgf/core/ring_buffer.h"
#include "tgf/core/small_vector.h"

int main() {
    {
        tgf::SmallVector<std::string, 2> v;
        v.emplace_back(std::string(40, 'a'));
        v.emplace_back(std::string(40, 'b'));
        CHECK(v.is_inline());
        // Aliasing: copy our own element while growing.
        std::string copy = v[0];
        v.emplace_back(std::move(copy));
        CHECK(!v.is_inline() && v.size() == 3 && v[2] == v[0]);
        auto moved = std::move(v);
        CHECK(moved.size() == 3 && v.empty());
        moved.pop_back();
        tgf::SmallVector<std::string, 2> small;
        small.emplace_back(std::string("x"));
        moved = std::move(small);
        CHECK(moved.size() == 1 && moved[0] == "x");
    }
    {
        tgf::SmallVector<std::unique_ptr<int>, 1> v;
        for (int i = 0; i < 100; ++i) v.emplace_back(std::make_unique<int>(i));
        CHECK(v.size() == 100 && *v[99] == 99);
    }
    { // random operations checked against std::map
        tgf::FlatHashMap<int, std::string> map;
        std::map<int, std::string> expected;
        std::srand(1234);
        for (int step = 0; step < 20000; ++step) {
            const int key = std::rand() % 500;
            if (std::rand() % 3 == 0) {
                CHECK(map.erase(key) == (expected.erase(key) == 1));
            } else {
                const std::string value = std::to_string(step);
                CHECK(map.insert_or_assign(key, value) != nullptr);
                expected[key] = value;
            }
            CHECK(map.size() == expected.size());
        }
        for (int key = 0; key < 500; ++key) {
            const std::string* found = map.find(key);
            const auto it = expected.find(key);
            CHECK(it == expected.end() ? found == nullptr : found && *found == it->second);
        }
    }
    {
        tgf::HandleMap<std::string> map;
        const tgf::Handle a = map.insert("a");
        const tgf::Handle b = map.insert("b");
        CHECK(map.get(a) && *map.get(a) == "a");
        CHECK(map.erase(a) && !map.erase(a) && !map.get(a));
        const tgf::Handle c = map.insert("c");
        CHECK(c.index == a.index && !map.get(a) && *map.get(c) == "c");
        CHECK(*map.get(b) == "b" && !map.get(tgf::Handle{}) && map.size() == 2);
    }
    {
        tgf::SpscRingBuffer<int, 64> ring;
        constexpr int kCount = 200000;
        std::thread producer([&] {
            for (int i = 0; i < kCount;) {
                if (ring.try_push(i))
                    ++i;
                else
                    std::this_thread::yield();
            }
        });
        for (int expected = 0; expected < kCount;) {
            int value = 0;
            if (ring.try_pop(value))
                CHECK(value == expected++);
            else
                std::this_thread::yield();
        }
        producer.join();
    }
    TEST_MAIN_END;
}
