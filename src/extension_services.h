#pragma once

#include "kicad_unstable_api/extension_api.h"

#include <cstdint>
#include <deque>
#include <map>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

namespace kua::proxy_internal
{

struct ExtensionServiceLookup
{
    uint64_t registration{};
    uint32_t version{};
    const void* api{};
    uint32_t api_size{};
};

using ExtensionServiceCallbackInvoker = void (*)(KUA_ExtensionServiceAvailabilityCallback callback,
                                                  uint32_t event_kind, uint64_t registration,
                                                  uint32_t service_version, const void* service_api,
                                                  uint32_t service_api_size, void* user_data);

/**
 * Host-owned registry for in-process, versioned extension service tables.
 *
 * Registry methods are internally synchronized. KUA's public wrappers restrict
 * access to the editor GUI thread so a borrowed service table cannot be used
 * concurrently with provider teardown.
 */
class ExtensionServiceRegistry
{
public:
    explicit ExtensionServiceRegistry(ExtensionServiceCallbackInvoker callback_invoker = nullptr);

    uint64_t register_service(const void* owner, const std::string& service_id, uint32_t version,
                              const void* api, uint32_t api_size);
    bool unregister_service(const void* owner, uint64_t registration);
    bool find_service(const std::string& service_id, uint32_t min_version, uint32_t max_version,
                      ExtensionServiceLookup* lookup) const;
    uint64_t observe_service(const void* owner, const std::string& service_id, uint32_t min_version,
                             uint32_t max_version, KUA_ExtensionServiceAvailabilityCallback callback,
                             void* user_data);
    bool unobserve_service(const void* owner, uint64_t subscription);

    void unregister_owner_services(const void* owner);
    void remove_owner_observers(const void* owner);

private:
    struct Provider
    {
        uint64_t registration{};
        const void* owner{};
        std::string service_id;
        uint32_t version{};
        const void* api{};
        uint32_t api_size{};
    };

    struct Observer
    {
        uint64_t subscription{};
        const void* owner{};
        std::string service_id;
        uint32_t min_version{};
        uint32_t max_version{};
        KUA_ExtensionServiceAvailabilityCallback callback{};
        void* user_data{};
        uint64_t notified_registration{};
    };

    struct Notification
    {
        uint32_t event_kind{};
        uint64_t registration{};
        uint64_t subscription{};
        std::string service_id;
        uint32_t service_version{};
    };

    uint64_t allocate_token_locked();
    void enqueue_locked(Notification notification, bool* should_dispatch);
    void drain_notifications();

    mutable std::mutex mutex_;
    std::map<std::string, Provider> providers_;
    std::unordered_map<uint64_t, Observer> observers_;
    std::deque<Notification> notifications_;
    uint64_t next_token_{1};
    bool dispatching_{};
    ExtensionServiceCallbackInvoker callback_invoker_{};
};

} // namespace kua::proxy_internal
