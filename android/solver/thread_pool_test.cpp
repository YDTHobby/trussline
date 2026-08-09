#include "ThreadPool.h"

#include <atomic>
#include <cstdio>
#include <functional>
#include <vector>

namespace {

int Fail(const char* message)
{
    std::fprintf(stderr, "thread-pool contract failed: %s\n", message);
    return 1;
}

} // namespace

int main()
{
    RoR::ThreadPool pool(2);
    std::atomic<int> async_value(0);
    std::shared_ptr<RoR::Task> task = pool.RunTask([&async_value]() { async_value.store(17); });
    task->join();
    if (async_value.load() != 17)
        return Fail("joined task did not complete");

    std::atomic<int> sum(0);
    std::vector<std::function<void()>> tasks;
    for (int i = 1; i <= 8; ++i)
        tasks.push_back([&sum, i]() { sum.fetch_add(i); });
    pool.Parallelize(tasks);
    if (sum.load() != 36)
        return Fail("parallel task collection did not complete exactly once");

    tasks.clear();
    pool.Parallelize(tasks);
    if (sum.load() != 36)
        return Fail("empty task collection changed state");

    return 0;
}
