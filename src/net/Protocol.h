#pragma once
#ifndef NET_PROTOCOL_H
#define NET_PROTOCOL_H

// Protocol v1 (MultiplayerSplitPlan.md §5.3, decisions Q42, Q55; rules P-1 to
// P-9). Nine messages, encoded with the vendored serialize 2.1.3 inside
// Protocol.cpp only: this header holds plain structs, so no wire-serialization
// type leaves src/net/ (rule R6). JSON stays for config files and saves.
//
// Bump kProtocolVersion whenever a message layout changes; a client and server
// with different versions refuse each other at the handshake (rule R5). The
// header, Hello's prefix and Reject's layout never change (P-1).
//
// v2: a Snapshot also carries each player's artifact (held, tier, mode) and
// which of the World save's Unlock pickups are taken, so a joined client sees
// what the server decided instead of its own untouched copy.
//
// v3: Items (CONTEXT.md). ItemRequest asks the server to drop, move between a
// Chest and the inventory, or trade; ItemState carries every player's
// inventory and Trade, every Chest and every dropped Item, whole each time.
//
// v4: the artifact is the inventory's (Player::ArtifactTier), so a Snapshot
// carries only its mode; the World save's pickups still lying in the world
// travel in ItemState, by id and count, beside the dropped Items.

#include <sim/GameEvents.h>
#include <sim/Items.h>
#include <sim/PlayerCommand.h>
#include <sim/Rules.h>
#include <sim/Slots.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <variant>

namespace Net {

	inline constexpr std::uint16_t kProtocolVersion = 4;
	inline constexpr std::uint16_t kDefaultPort     = 7777;
	inline constexpr int           kSnapshotRateHz  = 30;

	inline constexpr std::size_t kMaxMessage   = 2048; // every message, either way (P-2, P-7)
	inline constexpr std::size_t kHeaderBytes  = 3;    // {type u8, protocolVersion u16}
	inline constexpr int kMaxStations          = 64;   // refused above this when the World save loads (P-3)
	inline constexpr int kMaxNameBytes         = 24;   // printable ASCII (P-9)
	inline constexpr int kMaxCommandsPerMessage = 3;   // the last three, so one lost packet costs nothing
	inline constexpr int kStalkerStateCount    = 4;    // the locked FSM (Q32)
	inline constexpr int kMaxPickups           = 32;   // the World save's Unlock and Item pickups an ItemState carries
	inline constexpr int kMaxChests            = 16;   // Chests an ItemState carries
	inline constexpr int kMaxDrops             = 48;   // dropped Items the world holds at once: room for a leaving player's 12 stacks
	inline constexpr int kItemStateEveryTicks  = 30;   // ItemState goes out when it changes, and at least this often

	enum class MsgType : std::uint8_t {
		Hello = 1,       // C→S reliable: worldHash, name
		Welcome,         // S→C reliable: slot, tickRate, maxPlayers
		Reject,          // S→C reliable, then close with linger: reason
		Commands,        // C→S unreliable: 1–3 PlayerCommands
		Snapshot,        // S→C unreliable, 30 Hz
		StationRequest,  // C→S reliable: Claim / Release / Complete, station index (no slot)
		StationEvent,    // S→C reliable: Granted / Denied / Released / Completed, index, slot
		PlayerCaught,    // S→C reliable: slot
		RoundOver,       // S→C reliable: outcome, roundEpoch
		ItemRequest,     // C→S reliable: action, item, count, target (no slot)
		ItemState,       // S→C unreliable: inventories, Trades, Chests, dropped Items, whole
	};
	inline constexpr int kFirstMsgType = 1;
	inline constexpr int kLastMsgType  = 11;

	enum class RejectReason : std::uint8_t { VersionMismatch, WorldMismatch, ServerFull, Count };
	using StationAction = Sim::StationAction;
	enum class StalkerGait : std::uint8_t { Still, Walk, Sprint, Count };

	const char* RejectReasonName(RejectReason reason);

	struct HelloMsg        { std::uint64_t worldHash = 0; std::string name; };
	struct WelcomeMsg      { int slot = 0; int tickRate = 60; int maxPlayers = Sim::kDefaultMaxPlayers; };
	struct RejectMsg       { RejectReason reason = RejectReason::VersionMismatch; };
	struct CommandsMsg     { int count = 0; std::array<Sim::PlayerCommand, kMaxCommandsPerMessage> commands = {}; };

	struct SnapshotPlayer
	{
		int   slot = 0;
		float x = 0.0f, y = 0.0f, z = 0.0f;
		float yaw = 0.0f, pitch = 0.0f;
		bool  flashlight = false;
		bool  crouching = false;

		// The MiniGame the artifact is set to, -1..Sim::kArtifactTiers-1. Which
		// artifact is held follows from the inventory, in ItemState.
		int   artifactMode = 0;
	};

	struct SnapshotStalker
	{
		float x = 0.0f, y = 0.0f, z = 0.0f;
		float yaw = 0.0f;
		int   state = 0; // 0..kStalkerStateCount-1
		StalkerGait gait = StalkerGait::Still;
	};

	struct SnapshotStation
	{
		bool completed = false;
		int  holder = -1; // the Slot holding the claim, or -1
	};

	struct SnapshotMsg
	{
		std::uint32_t serverTick = 0; // never resets (P-8)
		std::uint32_t ackSeq = 0;     // the last command sequence applied for the receiver
		std::uint32_t roundEpoch = 0;
		int playerCount = 0;
		std::array<SnapshotPlayer, Sim::kMaxPlayers> players = {};
		bool hasStalker = false;
		SnapshotStalker stalker = {};
		int stationCount = 0; // must equal the StationTable's size on both ends
		std::array<SnapshotStation, kMaxStations> stations = {};
	};

	struct StationRequestMsg { StationAction action = StationAction::Claim; int stationIndex = 0; };
	struct StationEventMsg   { Sim::StationEventKind kind = Sim::StationEventKind::Granted; int stationIndex = 0; int slot = 0; };
	struct PlayerCaughtMsg   { int slot = 0; };
	struct RoundOverMsg      { Sim::RoundOutcome outcome = Sim::RoundOutcome::Caught; std::uint32_t roundEpoch = 0; };

	struct ItemRequestMsg
	{
		Sim::ItemAction action = Sim::ItemAction::Drop;
		int item = 0;   // 0..ITEM_COUNT-1
		int count = 0;  // 0..kMaxOfferCount
		int target = 0; // a Slot (TradeAsk)
	};

	// Stacks, at most N of them
	template <int N>
	struct StackList
	{
		int count = 0;
		std::array<Sim::ItemStack, N> stacks = {};
	};

	struct ItemStatePlayer
	{
		int slot = 0;
		StackList<Sim::kInventorySlots> inventory;
		int openChest = -1;    // -1..kMaxChests-1
		int tradePartner = -1; // -1..kMaxPlayers-1
		bool tradeAccepted = false;        // only sent with a partner
		StackList<Sim::kTradeSlots> offer; // counts up to kMaxOfferCount; may stand with no partner yet
	};

	// A pickup the World save placed, still lying in the world. The receiver has
	// its own copy of it under the same id.
	struct ItemStatePickup
	{
		std::uint32_t id = 0;
		int count = 1;        // 1..kMaxStackSize: an Item partly picked up holds fewer
	};

	// An Item a player dropped: the receiver lays it under the same id
	struct ItemStateDrop
	{
		std::uint32_t id = 0; // the server's object id
		int item = 0;
		int count = 1;        // 1..kMaxStackSize
		float x = 0.0f, y = 0.0f, z = 0.0f;
	};

	struct ItemStateMsg
	{
		int playerCount = 0;
		std::array<ItemStatePlayer, Sim::kMaxPlayers> players = {};
		int chestCount = 0; // in Scene::chests order
		std::array<StackList<Sim::kInventorySlots>, kMaxChests> chests = {};
		int pickupCount = 0; // a World save pickup not listed is no longer in the world
		std::array<ItemStatePickup, kMaxPickups> pickups = {};
		int dropCount = 0;
		std::array<ItemStateDrop, kMaxDrops> drops = {};
	};

	using Message = std::variant<HelloMsg, WelcomeMsg, RejectMsg, CommandsMsg, SnapshotMsg,
		StationRequestMsg, StationEventMsg, PlayerCaughtMsg, RoundOverMsg, ItemRequestMsg, ItemStateMsg>;

	MsgType TypeOf(const Message& message);

	// What indices are checked against, on both ends (S-2): the StationTable's
	// size, which a matching World save makes the same everywhere
	struct Limits
	{
		int stationCount = 0;
	};

	enum class DecodeError : std::uint8_t {
		None,
		TooShort,         // under the 3-byte header (P-2)
		TooLong,          // over kMaxMessage (P-2)
		UnknownType,
		VersionMismatch,  // header carries another protocol version; header() still says which message
		Malformed,        // the stream refused, or bytes were left over (serialize_end)
		OutOfRange,       // decoded, but a count, slot, index or name is outside the rules
	};

	const char* DecodeErrorName(DecodeError error);

	struct Header
	{
		MsgType type = MsgType::Hello;
		std::uint16_t version = 0;
	};

	// Reads only the frozen header (P-1). False for fewer than 3 bytes or an
	// unknown type.
	bool PeekHeader(std::span<const std::byte> bytes, Header& out);

	/**
	 * Encodes one message (P-3): a fixed buffer, Serialize, Flush, a span over
	 * the bytes. Every count, slot, index, enum and name is checked first, since
	 * the writer has no bounds check in a Release build (review B5); a message
	 * that breaks a limit is refused with an empty span. Non-finite floats are
	 * replaced with 0 first (P-4); FloatsReplaced() counts them.
	 * The span stays valid until the next Encode.
	 */
	class Encoder
	{
	public:
		std::span<const std::byte> Encode(const Message& message, const Limits& limits);
		int FloatsReplaced() const { return floatsReplaced; }

	private:
		alignas(8) std::array<std::uint8_t, kMaxMessage> buffer = {};
		int floatsReplaced = 0;
	};

	/**
	 * Decodes one message (P-2): refuses under 3 or over 2048 bytes, copies the
	 * payload into a member buffer with 8 bytes of slack (the reader loads up to
	 * 7 bytes past the data), never reads a transport buffer directly, and
	 * decodes into owned structs. A message from another protocol version is
	 * refused as VersionMismatch, except Reject, whose layout is frozen.
	 */
	class Decoder
	{
	public:
		DecodeError Decode(std::span<const std::byte> bytes, const Limits& limits, Message& out, Header* header = nullptr);

	private:
		alignas(8) std::array<std::uint8_t, kMaxMessage + 8> scratch = {};
	};

	// The largest each message can be at the protocol's maximum counts, measured
	// with serialize's MeasureStream. For the N3 test and the bandwidth budget.
	std::size_t MeasureMaxBytes(MsgType type);

	// A name is at most 24 bytes of printable ASCII (P-9)
	bool IsValidName(const std::string& name);
}

#endif
