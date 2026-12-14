#include "extension_services.h"

#include <cstdint>
#include <cstdio>
#include <vector>

namespace
{

struct Event
{
    uint32_t kind{};
    uint64_t registration{};
    uint32_t version{};
    const void* api{};
    uint32_t api_size{};
};

void record_event(uint32_t kind, uint64_t registration, uint32_t version, const void* api, uint32_t api_size,
                  void* user_data)
{
    auto* events = static_cast<std::vector<Event>*>(user_data);
    events->push_back({kind, registration, version, api, api_size});
}

struct ReentrantObserver
{
    kua::proxy_internal::ExtensionServiceRegistry* registry{};
    const void* owner{};
    uint64_t subscription{};
    std::vector<Event>* events{};
};

struct ReentrantWithdrawal
{
    kua::proxy_internal::ExtensionServiceRegistry* registry{};
    const void* provider_owner{};
    std::vector<Event>* events{};
    bool unregister_returned{};
};

void unregister_provider_on_available(uint32_t kind, uint64_t registration, uint32_t version, const void* api,
                                      uint32_t api_size, void* user_data)
{
    auto* state = static_cast<ReentrantWithdrawal*>(user_data);
    state->events->push_back({kind, registration, version, api, api_size});
    if (kind == KUA_EXTENSION_SERVICE_AVAILABLE)
        state->unregister_returned = state->registry->unregister_service(state->provider_owner, registration);
}

void unobserve_on_available(uint32_t kind, uint64_t registration, uint32_t version, const void* api, uint32_t api_size,
                            void* user_data)
{
    auto* state = static_cast<ReentrantObserver*>(user_data);
    state->events->push_back({kind, registration, version, api, api_size});
    if (kind == KUA_EXTENSION_SERVICE_AVAILABLE)
        state->registry->unobserve_service(state->owner, state->subscription);
}

} // namespace

int main()
{
    const auto fail = [](int code) {
        std::fprintf(stderr, "extension service registry test failed at check %d\\n", code);
        return code;
    };
    using kua::proxy_internal::ExtensionServiceLookup;
    using kua::proxy_internal::ExtensionServiceRegistry;

    int provider_owner = 0;
    int first_consumer_owner = 0;
    int second_consumer_owner = 0;
    int wrong_owner = 0;
    const uint32_t hotkey_api_v1 = 1;
    const uint32_t hotkey_api_v2 = 2;

    ExtensionServiceRegistry registry;

    std::vector<Event> first_events;
    std::vector<Event> second_events;
    const uint64_t first_subscription =
        registry.observe_service(&first_consumer_owner, "org.example.hotkeys", 1, 1, &record_event, &first_events);
    const uint64_t second_subscription =
        registry.observe_service(&second_consumer_owner, "org.example.hotkeys", 1, 2, &record_event, &second_events);
    if (!first_subscription || !second_subscription || !first_events.empty() || !second_events.empty())
        return fail(1);

    const uint64_t registration =
        registry.register_service(&provider_owner, "org.example.hotkeys", 1, &hotkey_api_v1, sizeof(hotkey_api_v1));
    if (!registration || first_events.size() != 1 || second_events.size() != 1)
        return fail(2);
    if (first_events[0].kind != KUA_EXTENSION_SERVICE_AVAILABLE || first_events[0].registration != registration ||
        first_events[0].version != 1 || first_events[0].api != &hotkey_api_v1 ||
        first_events[0].api_size != sizeof(hotkey_api_v1))
        return fail(3);

    ExtensionServiceLookup lookup{};
    if (!registry.find_service("org.example.hotkeys", 1, 1, &lookup) || lookup.registration != registration ||
        lookup.version != 1 || lookup.api != &hotkey_api_v1 || lookup.api_size != sizeof(hotkey_api_v1))
        return fail(4);
    if (registry.find_service("org.example.hotkeys", 2, 2, &lookup) || lookup.api != nullptr)
        return fail(5);
    if (registry.register_service(&wrong_owner, "org.example.hotkeys", 1, &hotkey_api_v1, sizeof(hotkey_api_v1)) != 0)
        return fail(6);
    if (registry.unregister_service(&wrong_owner, registration))
        return fail(7);
    if (!registry.find_service("org.example.hotkeys", 1, 1, &lookup))
        return fail(8);

    if (!registry.unregister_service(&provider_owner, registration) || first_events.size() != 2 ||
        second_events.size() != 2)
        return fail(9);
    if (first_events[1].kind != KUA_EXTENSION_SERVICE_UNAVAILABLE || first_events[1].registration != registration ||
        first_events[1].api != nullptr || first_events[1].api_size != 0)
        return fail(10);
    if (registry.find_service("org.example.hotkeys", 1, 2, &lookup) || lookup.registration != 0)
        return fail(11);
    if (registry.unregister_service(&provider_owner, registration))
        return fail(12);

    // A compatible observer registered after a provider immediately receives AVAILABLE.
    const uint64_t second_registration =
        registry.register_service(&provider_owner, "org.example.hotkeys", 2, &hotkey_api_v2, sizeof(hotkey_api_v2));
    if (!second_registration || first_events.size() != 2 || second_events.size() != 3 ||
        second_events[2].kind != KUA_EXTENSION_SERVICE_AVAILABLE || second_events[2].version != 2 ||
        second_events[2].registration != second_registration)
        return fail(13);
    std::vector<Event> late_events;
    const uint64_t late_subscription =
        registry.observe_service(&first_consumer_owner, "org.example.hotkeys", 2, 2, &record_event, &late_events);
    if (!late_subscription || late_events.size() != 1 || late_events[0].kind != KUA_EXTENSION_SERVICE_AVAILABLE ||
        late_events[0].registration != second_registration || late_events[0].api != &hotkey_api_v2)
        return fail(14);
    if (!registry.find_service("org.example.hotkeys", 2, 2, &lookup) || lookup.registration != second_registration ||
        lookup.api != &hotkey_api_v2)
        return fail(15);

    // A reentrant unsubscription must prevent any later queued callback.
    std::vector<Event> reentrant_events;
    ReentrantObserver reentrant{&registry, &second_consumer_owner, 0, &reentrant_events};
    reentrant.subscription = registry.observe_service(&second_consumer_owner, "org.example.reentrant", 1, 1,
                                                      &unobserve_on_available, &reentrant);
    if (!reentrant.subscription)
        return fail(16);
    const uint64_t reentrant_registration =
        registry.register_service(&provider_owner, "org.example.reentrant", 1, &hotkey_api_v1, sizeof(hotkey_api_v1));
    if (!reentrant_registration || reentrant_events.size() != 1 ||
        reentrant_events[0].kind != KUA_EXTENSION_SERVICE_AVAILABLE)
        return fail(17);
    if (!registry.unregister_service(&provider_owner, reentrant_registration) || reentrant_events.size() != 1)
        return fail(18);

    // A provider may withdraw itself from an AVAILABLE callback. Consumers must
    // receive UNAVAILABLE before that nested unregister call returns.
    std::vector<Event> nested_events;
    ReentrantWithdrawal withdrawal{&registry, &provider_owner, &nested_events, false};
    const uint64_t nested_subscription = registry.observe_service(&second_consumer_owner, "org.example.nested", 1, 1,
                                                                  &unregister_provider_on_available, &withdrawal);
    if (!nested_subscription)
        return fail(24);
    const uint64_t nested_registration =
        registry.register_service(&provider_owner, "org.example.nested", 1, &hotkey_api_v1, sizeof(hotkey_api_v1));
    if (!nested_registration || !withdrawal.unregister_returned || nested_events.size() != 2 ||
        nested_events[0].kind != KUA_EXTENSION_SERVICE_AVAILABLE ||
        nested_events[1].kind != KUA_EXTENSION_SERVICE_UNAVAILABLE ||
        nested_events[0].registration != nested_registration || nested_events[1].registration != nested_registration)
        return fail(25);

    // Owner teardown withdraws every remaining service and notifies matched consumers.
    registry.unregister_owner_services(&provider_owner);
    ExtensionServiceLookup absent{};
    if (registry.find_service("org.example.hotkeys", 1, 2, &absent))
        return fail(19);
    if (second_events.size() != 4 || second_events[3].kind != KUA_EXTENSION_SERVICE_UNAVAILABLE ||
        second_events[3].registration != second_registration || second_events[3].api != nullptr)
        return fail(22);
    if (late_events.size() != 2 || late_events[1].kind != KUA_EXTENSION_SERVICE_UNAVAILABLE ||
        late_events[1].registration != second_registration || late_events[1].api != nullptr)
        return fail(23);
    if (!registry.unobserve_service(&first_consumer_owner, first_subscription) ||
        !registry.unobserve_service(&second_consumer_owner, second_subscription) ||
        !registry.unobserve_service(&first_consumer_owner, late_subscription) ||
        !registry.unobserve_service(&second_consumer_owner, nested_subscription))
        return fail(20);
    if (registry.unobserve_service(&first_consumer_owner, first_subscription))
        return fail(21);

    return 0;
}
