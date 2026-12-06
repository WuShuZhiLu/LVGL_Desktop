/**
 * @file    async_task.h
 * @brief   后台任务:耗时操作在工作线程执行,结果回到 UI 线程应用
 * @note    LVGL 非线程安全。work 中禁止访问 LVGL 对象和 UI 状态,只产出纯数据;
 *          apply 在 UI 线程执行,可安全更新界面。应用退出前调用 async_cancel_all()。
 */
#ifndef LDESK_ASYNC_TASK_H
#define LDESK_ASYNC_TASK_H

#include <lvgl.h>

#include <atomic>
#include <functional>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

namespace ldesk
{

namespace async_detail
{

struct Task
{
    std::shared_ptr<void> result;              ///< work 的产出
    std::function<void()> apply;               ///< UI 线程执行的回调
    std::atomic<bool> done{false};             ///< work 是否已完成
    bool cancelled = false;                    ///< 取消后不再应用结果
    lv_timer_t *timer = nullptr;               ///< 轮询完成状态的定时器
};

inline std::mutex &tasks_mutex()
{
    static std::mutex mutex;
    return mutex;
}

inline std::vector<std::shared_ptr<Task>> &tasks()
{
    static std::vector<std::shared_ptr<Task>> tasks;
    return tasks;
}

inline void task_timer_cb(lv_timer_t *timer)
{
    const auto task = *static_cast<std::shared_ptr<Task> *>(lv_timer_get_user_data(timer));
    if (!task->done.load())
    {
        return;
    }
    delete static_cast<std::shared_ptr<Task> *>(lv_timer_get_user_data(timer));
    lv_timer_delete(timer);
    task->timer = nullptr;
    {
        const std::lock_guard<std::mutex> lock(tasks_mutex());
        auto &list = tasks();
        for (auto it = list.begin(); it != list.end(); ++it)
        {
            if (it->get() == task.get())
            {
                list.erase(it);
                break;
            }
        }
    }
    if (!task->cancelled)
    {
        task->apply();
    }
}

} /* namespace async_detail */

/**
 * @brief  提交后台任务
 * @param  work  在工作线程执行,返回纯数据
 * @param  apply 在 UI 线程执行,收到 work 的返回值
 * @note   须在 UI 线程调用;work 抛出的异常被忽略,apply 不会执行
 */
template <typename T>
void async_run(std::function<T()> work, std::function<void(const T &)> apply)
{
    const auto task = std::make_shared<async_detail::Task>();
    const auto *slot = new std::shared_ptr<async_detail::Task>(task);
    task->apply = [task, apply]()
    {
        apply(*std::static_pointer_cast<T>(task->result));
    };
    {
        const std::lock_guard<std::mutex> lock(async_detail::tasks_mutex());
        async_detail::tasks().push_back(task);
    }
    std::thread([task, work]()
    {
        try
        {
            task->result = std::static_pointer_cast<void>(std::make_shared<T>(work()));
        }
        catch (...)
        {
        }
        task->done.store(true);
    }).detach();
    task->timer = lv_timer_create(async_detail::task_timer_cb, 40,
                                  const_cast<void *>(static_cast<const void *>(slot)));
}

/**
 * @brief  取消所有未应用的后台任务,应用退出时调用
 * @note   正在执行的 work 无法中断,但其结果不会再回到 UI 线程
 */
inline void async_cancel_all()
{
    const std::lock_guard<std::mutex> lock(async_detail::tasks_mutex());
    for (const auto &task : async_detail::tasks())
    {
        task->cancelled = true;
        if (task->timer != nullptr)
        {
            delete static_cast<std::shared_ptr<async_detail::Task> *>(lv_timer_get_user_data(task->timer));
            lv_timer_delete(task->timer);
            task->timer = nullptr;
        }
    }
    async_detail::tasks().clear();
}

} /* namespace ldesk */

#endif /* LDESK_ASYNC_TASK_H */
