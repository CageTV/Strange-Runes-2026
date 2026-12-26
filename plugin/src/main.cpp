#include "PCH.h"
#include "Runes.h"
#include "Debug.h"
#include "PlayerRunes.h"

namespace
{
	std::optional<Runes::Event> Parse(const RE::BSFixedString& a_tag)
	{
		using E = Runes::Event;
		// BSFixedString comparison ignores case, like Papyrus
		if (a_tag == "BeginCastLeft") return E::kBeginCastLeft;
		if (a_tag == "BeginCastRight") return E::kBeginCastRight;
		if (a_tag == "MLh_SpellFire_Event") return E::kSpellFireLeft;
		if (a_tag == "MRh_SpellFire_Event") return E::kSpellFireRight;
		if (a_tag == "CastStop") return E::kCastStop;
		if (a_tag == "weaponDraw") return E::kWeaponDraw;
		if (a_tag == "weaponSheathe") return E::kWeaponSheathe;
		return std::nullopt;
	}

	// Animation events can arrive on a worker thread, so the work is queued to the main thread
	void Queue(RE::Actor* a_actor, std::function<void(RE::Actor*)> a_work)
	{
		SKSE::GetTaskInterface()->AddTask([handle = a_actor->GetHandle(), work = std::move(a_work)] {
			if (const auto actor = handle.get(); actor) {
				work(actor.get());
			}
		});
	}

	// Every NPC is a Character, so one vtable hook covers all of them: nothing to register per actor,
	// nothing to register again after a race switch or a 3D reload
	struct AnimEventHook
	{
		static RE::BSEventNotifyControl thunk(RE::BSTEventSink<RE::BSAnimationGraphEvent>* a_this,
			const RE::BSAnimationGraphEvent* a_event, RE::BSTEventSource<RE::BSAnimationGraphEvent>* a_source)
		{
			if (a_event && a_event->holder) {
				if (const auto event = Parse(a_event->tag)) {
					auto* actor = const_cast<RE::TESObjectREFR*>(a_event->holder)->As<RE::Actor>();
					if (actor) {
						Queue(actor, [e = *event](RE::Actor* a_actor) { Runes::OnAnimEvent(a_actor, e); });
					}
				}
			}
			return func(a_this, a_event, a_source);
		}
		static inline REL::Relocation<decltype(thunk)> func;

		static void Install()
		{
			REL::Relocation<std::uintptr_t> vtable{ RE::VTABLE_Character[2] };
			func = vtable.write_vfunc(0x1, thunk);
		}
	};

	struct PlayerAnimEventHook
	{
		static RE::BSEventNotifyControl thunk(RE::BSTEventSink<RE::BSAnimationGraphEvent>* a_this,
			const RE::BSAnimationGraphEvent* a_event, RE::BSTEventSource<RE::BSAnimationGraphEvent>* a_source)
		{
			if (a_event && a_event->holder && a_event->holder->IsPlayerRef()) {
				if (const auto event = Parse(a_event->tag)) {
					SKSE::GetTaskInterface()->AddTask([e = *event] { PlayerRunes::OnAnimEvent(e); });
				}
			}
			return func(a_this, a_event, a_source);
		}
		static inline REL::Relocation<decltype(thunk)> func;

		static void Install()
		{
			REL::Relocation<std::uintptr_t> vtable{ RE::VTABLE_PlayerCharacter[2] };
			func = vtable.write_vfunc(0x1, thunk);
		}
	};

	class Events :
		public RE::BSTEventSink<RE::TESEquipEvent>,
		public RE::BSTEventSink<RE::TESDeathEvent>,
		public RE::BSTEventSink<RE::TESObjectLoadedEvent>
	{
	public:
		static Events* GetSingleton()
		{
			static Events singleton;
			return &singleton;
		}

		RE::BSEventNotifyControl ProcessEvent(const RE::TESEquipEvent* a_event, RE::BSTEventSource<RE::TESEquipEvent>*) override
		{
			if (a_event && a_event->actor) {
				if (auto* actor = a_event->actor->As<RE::Actor>()) {
					Queue(actor, [object = a_event->baseObject, equipped = a_event->equipped](RE::Actor* a_actor) {
						if (a_actor->IsPlayerRef()) {
							PlayerRunes::OnEquip(RE::TESForm::LookupByID(object), equipped);
						} else {
							Runes::OnEquip(a_actor, RE::TESForm::LookupByID(object), equipped);
						}
					});
				}
			}
			return RE::BSEventNotifyControl::kContinue;
		}

		RE::BSEventNotifyControl ProcessEvent(const RE::TESDeathEvent* a_event, RE::BSTEventSource<RE::TESDeathEvent>*) override
		{
			if (a_event && a_event->actorDying) {
				if (auto* actor = a_event->actorDying->As<RE::Actor>()) {
					Queue(actor, [](RE::Actor* a_actor) { Runes::RemoveAll(a_actor, "died"); });
				}
			}
			return RE::BSEventNotifyControl::kContinue;
		}

		// An NPC coming into the world may still carry a rune from the save
		RE::BSEventNotifyControl ProcessEvent(const RE::TESObjectLoadedEvent* a_event, RE::BSTEventSource<RE::TESObjectLoadedEvent>*) override
		{
			if (a_event && a_event->loaded) {
				if (auto* actor = RE::TESForm::LookupByID<RE::Actor>(a_event->formID)) {
					Queue(actor, [](RE::Actor* a_actor) { Runes::RemoveAll(a_actor, "leftover on load"); });
				}
			}
			return RE::BSEventNotifyControl::kContinue;
		}
	};

	void Sweep()
	{
#ifdef SR_LEGACY_COMMONLIB
		RE::ProcessLists::GetSingleton()->ForEachHighActor([](RE::Actor& a_ref) {
			auto* a_actor = &a_ref;
#else
		RE::ProcessLists::GetSingleton()->ForEachHighActor([](RE::Actor* a_actor) {
#endif
			Runes::RemoveAll(a_actor, "leftover in save");
			return RE::BSContainer::ForEachResult::kContinue;
		});
	}

	void OnMessage(SKSE::MessagingInterface::Message* a_message)
	{
		static bool active = false;
		switch (a_message->type) {
		case SKSE::MessagingInterface::kDataLoaded:
			active = Runes::LoadForms();
			if (!active) {
				SKSE::log::warn("StrangeRunes.esp is not loaded; nothing to do");
				return;
			}
			AnimEventHook::Install();
			if (PlayerRunes::Load()) {
				PlayerAnimEventHook::Install();
			}
			{
				auto* holder = RE::ScriptEventSourceHolder::GetSingleton();
				holder->AddEventSink<RE::TESEquipEvent>(Events::GetSingleton());
				holder->AddEventSink<RE::TESDeathEvent>(Events::GetSingleton());
				holder->AddEventSink<RE::TESObjectLoadedEvent>(Events::GetSingleton());
			}
			SKSE::log::info("runes active");
			break;
		case SKSE::MessagingInterface::kPreLoadGame:
		case SKSE::MessagingInterface::kNewGame:
			Debug::Load();
			Runes::Forget();
			PlayerRunes::Forget();
			break;
		case SKSE::MessagingInterface::kPostLoadGame:
			if (active) {
				SKSE::GetTaskInterface()->AddTask(Sweep);
				SKSE::GetTaskInterface()->AddTask(PlayerRunes::AfterLoad);
			}
			break;
		}
	}

	void SetupLog()
	{
		if (const auto dir = SKSE::log::log_directory()) {
			auto sink = std::make_shared<spdlog::sinks::basic_file_sink_mt>((*dir / "StrangeRunesNG.log").string(), true);
			auto log = std::make_shared<spdlog::logger>("StrangeRunesNG", std::move(sink));
			log->set_level(spdlog::level::info);
			log->flush_on(spdlog::level::info);
			spdlog::set_default_logger(std::move(log));
		}
	}
}

SKSEPluginLoad(const SKSE::LoadInterface* a_skse)
{
	SKSE::Init(a_skse);
	SetupLog();
	SKSE::log::info("StrangeRunes2026 1.0.0, game {}", REL::Module::get().version().string());
	SKSE::GetMessagingInterface()->RegisterListener(OnMessage);
	return true;
}
