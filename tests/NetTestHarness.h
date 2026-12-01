#pragma once
#ifndef NET_TEST_HARNESS_H
#define NET_TEST_HARNESS_H

// What the server and client suites share (ServerClientTests, RemoteClientTests):
// a small in-memory hub standing in for the network, since several clients need
// several connections and Loopback joins exactly two ends, and the scenes they
// play in.

#include <raylib.h>

#include <Scene.h>
#include <SaveSystem.h>
#include <net/NetTransport.h>

#include <algorithm>
#include <deque>
#include <memory>
#include <span>
#include <string_view>
#include <vector>

// ---- An in-memory network with one server and many clients ----------------

struct Hub
{
	struct Item { Net::NetEventType type; Net::ConnectionId connection; std::vector<std::byte> bytes; };

	struct ServerEnd final : Net::INetTransport
	{
		Hub* hub = nullptr;
		std::deque<Item> inbox;
		std::vector<Item> delivered;

		bool Listen(std::uint16_t) override { return true; }
		Net::ConnectionId Connect(std::string_view) override { return Net::kInvalidConnection; }
		void Disconnect(Net::ConnectionId c) override { hub->CloseFromServer(c); }
		bool Send(Net::ConnectionId c, std::span<const std::byte> data, Net::Delivery) override { return hub->ToClient(c, data); }
		std::size_t Poll(std::span<Net::NetEvent> out) override { return Drain(inbox, delivered, out); }
		Net::NetStats Stats(Net::ConnectionId) const override { return {}; }
	};

	struct ClientEnd final : Net::INetTransport
	{
		Hub* hub = nullptr;
		Net::ConnectionId id = 0;
		bool open = false;
		std::deque<Item> inbox;
		std::vector<Item> delivered;

		bool Listen(std::uint16_t) override { return false; }
		Net::ConnectionId Connect(std::string_view) override { open = true; hub->Open(*this); return id; }
		void Disconnect(Net::ConnectionId) override { if (open) { open = false; hub->CloseFromClient(*this); } }
		bool Send(Net::ConnectionId, std::span<const std::byte> data, Net::Delivery) override
		{
			if (!open) { return false; }
			hub->server.inbox.push_back({ Net::NetEventType::Message, id, { data.begin(), data.end() } });
			return true;
		}
		std::size_t Poll(std::span<Net::NetEvent> out) override { return Drain(inbox, delivered, out); }
		Net::NetStats Stats(Net::ConnectionId) const override { return {}; }
	};

	static std::size_t Drain(std::deque<Item>& inbox, std::vector<Item>& delivered, std::span<Net::NetEvent> out)
	{
		delivered.clear();
		const std::size_t n = std::min(out.size(), inbox.size());
		for (std::size_t i = 0; i < n; ++i) { delivered.push_back(std::move(inbox.front())); inbox.pop_front(); }
		for (std::size_t i = 0; i < n; ++i)
		{
			out[i].type = delivered[i].type;
			out[i].connection = delivered[i].connection;
			out[i].payload = { delivered[i].bytes.data(), delivered[i].bytes.size() };
		}
		return n;
	}

	ServerEnd server;
	std::vector<std::unique_ptr<ClientEnd>> clients;

	Hub() { server.hub = this; }

	ClientEnd& NewClient()
	{
		auto end = std::make_unique<ClientEnd>();
		end->hub = this;
		end->id = static_cast<Net::ConnectionId>(clients.size() + 1);
		clients.push_back(std::move(end));
		return *clients.back();
	}

	void Open(ClientEnd& c)
	{
		server.inbox.push_back({ Net::NetEventType::Connected, c.id, {} });
		c.inbox.push_back({ Net::NetEventType::Connected, c.id, {} });
	}

	bool ToClient(Net::ConnectionId id, std::span<const std::byte> data)
	{
		for (auto& c : clients)
		{
			if (c->id == id && c->open) { c->inbox.push_back({ Net::NetEventType::Message, id, { data.begin(), data.end() } }); return true; }
		}
		return false;
	}

	void CloseFromServer(Net::ConnectionId id)
	{
		for (auto& c : clients)
		{
			if (c->id == id && c->open)
			{
				// Linger: what was sent before the close still arrives
				c->open = false;
				c->inbox.push_back({ Net::NetEventType::Disconnected, id, {} });
			}
		}
	}

	void CloseFromClient(ClientEnd& c)
	{
		server.inbox.push_back({ Net::NetEventType::Disconnected, c.id, {} });
	}
};

// ---- Scenes --------------------------------------------------------------

inline SceneManagement::Scene* ChunkScene()
{
	SceneManagement::Scene* scene = SceneManagement::Scene_new();
	scene->SetSpawnPoint(Vector3(20, 2, 0));
	SaveSystem::LoadWorld("chunk_1", *scene);
	return scene;
}

// A floor and three stations in a row, everything unlocked, nothing timed
inline SceneManagement::Scene* StationScene(float minimumSeconds = 0.0f)
{
	SceneManagement::Scene* scene = SceneManagement::Scene_new();
	scene->SetSpawnPoint(Vector3(0, 1, 0));
	for (int i = 0; i < 3; ++i)
	{
		InteractableObject station(INTERACT_MINIGAME, MINI_GAME_CRANE_ID, 0);
		station.name = "Station";
		station.minimumSeconds = minimumSeconds;
		station.rigidBody3D.Teleport(Vector3(static_cast<float>(i) * 4.0f, 1, 5));
		station.rigidBody3D.isStatic = true;
		scene->gameMap.SpawnInteractable(station);
	}
	scene->OnWorldLoaded();
	scene->ForEachPlayer([](int, Player& p) { p.inventory.Add(Sim::ArtifactItemForTier(MINI_GAME_RO_SHAM_BOO_ID), 1); p.rigidBody3D.SetGravity(0, 0, 0); });
	return scene;
}

#endif
