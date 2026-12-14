#include "extension_services.h"

#include <algorithm>
#include <utility>

namespace kua::proxy_internal
{

ExtensionServiceRegistry::ExtensionServiceRegistry(ExtensionServiceCallbackInvoker callback_invoker)
    : callback_invoker_(callback_invoker)
{
}

uint64_t ExtensionServiceRegistry::allocate_token_locked()
{
    for (;;) {
        const uint64_t candidate = next_token_++;
        if (next_token_ == 0)
            next_token_ = 1;

        if (candidate != 0 && observers_.find(candidate) == observers_.end()) {
            const bool provider_uses_token =
                std::any_of(providers_.begin(), providers_.end(), [candidate](const auto& entry) {
                    return entry.second.registration == candidate;
                });
            if (!provider_uses_token)
                return candidate;
        }
    }
}

void ExtensionServiceRegistry::enqueue_locked(Notification notification, bool* should_dispatch)
{
    notifications_.push_back(std::move(notification));
    if (!dispatching_) {
        dispatching_ = true;
        *should_dispatch = true;
    }
}

uint64_t ExtensionServiceRegistry::register_service(const void* owner, const std::string& service_id,
                                                     uint32_t version, const void* api, uint32_t api_size)
{
    if (!owner || service_id.empty() || version == 0 || !api || api_size == 0)
        return 0;

    uint64_t registration = 0;
    bool should_dispatch = false;

    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (providers_.find(service_id) != providers_.end())
            return 0;

        registration = allocate_token_locked();
        Provider provider{};
        provider.registration = registration;
        provider.owner = owner;
        provider.service_id = service_id;
        provider.version = version;
        provider.api = api;
        provider.api_size = api_size;
        providers_.emplace(service_id, std::move(provider));

        for (const auto& [subscription, observer] : observers_) {
            if (observer.service_id == service_id && version >= observer.min_version &&
                version <= observer.max_version) {
                enqueue_locked({KUA_EXTENSION_SERVICE_AVAILABLE, registration, subscription, service_id, version},
                               &should_dispatch);
            }
        }
    }

    if (should_dispatch)
        drain_notifications();

    return registration;
}

bool ExtensionServiceRegistry::unregister_service(const void* owner, uint64_t registration)
{
    if (!owner || registration == 0)
        return false;

    bool found = false;
    bool should_dispatch = false;

    {
        std::lock_guard<std::mutex> lock(mutex_);
        auto provider = providers_.end();
        for (auto it = providers_.begin(); it != providers_.end(); ++it) {
            if (it->second.registration == registration) {
                provider = it;
                break;
            }
        }

        if (provider == providers_.end() || provider->second.owner != owner)
            return false;

        const std::string service_id = provider->second.service_id;
        const uint32_t service_version = provider->second.version;
        providers_.erase(provider);
        found = true;

        for (const auto& [subscription, observer] : observers_) {
            if (observer.service_id == service_id && observer.notified_registration == registration) {
                enqueue_locked({KUA_EXTENSION_SERVICE_UNAVAILABLE, registration, subscription, service_id,
                                service_version},
                               &should_dispatch);
            }
        }
    }

    if (should_dispatch)
        drain_notifications();

    return found;
}

bool ExtensionServiceRegistry::find_service(const std::string& service_id, uint32_t min_version,
                                             uint32_t max_version, ExtensionServiceLookup* lookup) const
{
    if (lookup)
        *lookup = {};

    if (!lookup || service_id.empty() || min_version == 0 || max_version == 0 || min_version > max_version)
        return false;

    std::lock_guard<std::mutex> lock(mutex_);
    const auto provider = providers_.find(service_id);
    if (provider == providers_.end() || provider->second.version < min_version ||
        provider->second.version > max_version)
        return false;

    lookup->registration = provider->second.registration;
    lookup->version = provider->second.version;
    lookup->api = provider->second.api;
    lookup->api_size = provider->second.api_size;
    return true;
}

uint64_t ExtensionServiceRegistry::observe_service(const void* owner, const std::string& service_id,
                                                    uint32_t min_version, uint32_t max_version,
                                                    KUA_ExtensionServiceAvailabilityCallback callback,
                                                    void* user_data)
{
    if (!owner || service_id.empty() || min_version == 0 || max_version == 0 || min_version > max_version ||
        !callback)
        return 0;

    uint64_t subscription = 0;
    bool should_dispatch = false;

    {
        std::lock_guard<std::mutex> lock(mutex_);
        subscription = allocate_token_locked();
        Observer observer{};
        observer.subscription = subscription;
        observer.owner = owner;
        observer.service_id = service_id;
        observer.min_version = min_version;
        observer.max_version = max_version;
        observer.callback = callback;
        observer.user_data = user_data;

        const auto provider = providers_.find(service_id);
        if (provider != providers_.end() && provider->second.version >= min_version &&
            provider->second.version <= max_version) {
            observer.notified_registration = provider->second.registration;
            enqueue_locked({KUA_EXTENSION_SERVICE_AVAILABLE, provider->second.registration, subscription,
                            service_id, provider->second.version},
                           &should_dispatch);
        }

        observers_.emplace(subscription, std::move(observer));
    }

    if (should_dispatch)
        drain_notifications();

    return subscription;
}

bool ExtensionServiceRegistry::unobserve_service(const void* owner, uint64_t subscription)
{
    if (!owner || subscription == 0)
        return false;

    std::lock_guard<std::mutex> lock(mutex_);
    const auto observer = observers_.find(subscription);
    if (observer == observers_.end() || observer->second.owner != owner)
        return false;

    observers_.erase(observer);
    return true;
}

void ExtensionServiceRegistry::unregister_owner_services(const void* owner)
{
    if (!owner)
        return;

    std::vector<uint64_t> registrations;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        for (const auto& [service_id, provider] : providers_) {
            (void)service_id;
            if (provider.owner == owner)
                registrations.push_back(provider.registration);
        }
    }

    for (uint64_t registration : registrations)
        unregister_service(owner, registration);
}

void ExtensionServiceRegistry::remove_owner_observers(const void* owner)
{
    if (!owner)
        return;

    std::lock_guard<std::mutex> lock(mutex_);
    for (auto it = observers_.begin(); it != observers_.end();) {
        if (it->second.owner == owner)
            it = observers_.erase(it);
        else
            ++it;
    }
}

void ExtensionServiceRegistry::drain_notifications()
{
    for (;;) {
        Notification notification{};
        KUA_ExtensionServiceAvailabilityCallback callback = nullptr;
        void* user_data = nullptr;
        const void* service_api = nullptr;
        uint32_t service_api_size = 0;
        bool invoke = false;

        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (notifications_.empty()) {
                dispatching_ = false;
                return;
            }

            notification = std::move(notifications_.front());
            notifications_.pop_front();

            const auto observer = observers_.find(notification.subscription);
            if (observer == observers_.end())
                continue;

            if (notification.event_kind == KUA_EXTENSION_SERVICE_AVAILABLE) {
                const auto provider = providers_.find(notification.service_id);
                if (provider == providers_.end() ||
                    provider->second.registration != notification.registration ||
                    provider->second.version != notification.service_version ||
                    observer->second.service_id != notification.service_id ||
                    notification.service_version < observer->second.min_version ||
                    notification.service_version > observer->second.max_version ||
                    observer->second.notified_registration != 0)
                    continue;

                observer->second.notified_registration = notification.registration;
                service_api = provider->second.api;
                service_api_size = provider->second.api_size;
                invoke = true;
            } else if (notification.event_kind == KUA_EXTENSION_SERVICE_UNAVAILABLE) {
                if (observer->second.notified_registration != notification.registration)
                    continue;

                observer->second.notified_registration = 0;
                invoke = true;
            }

            if (invoke) {
                callback = observer->second.callback;
                user_data = observer->second.user_data;
            }
        }

        if (!invoke || !callback)
            continue;

        if (callback_invoker_) {
            callback_invoker_(callback, notification.event_kind, notification.registration,
                              notification.service_version, service_api, service_api_size, user_data);
        } else {
            try {
                callback(notification.event_kind, notification.registration, notification.service_version,
                         service_api, service_api_size, user_data);
            } catch (...) {
                // A service notification is an extension callback boundary.
                // Never let an exception unwind through the KUA host.
            }
        }
    }
}

} // namespace kua::proxy_internal
