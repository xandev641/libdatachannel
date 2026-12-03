#include "impl/channel.hpp"
#include "impl/queue.hpp"

#include <future>
#include <iostream>
#include <vector>

using namespace rtc;

class OrderedChannel : public impl::Channel {
public:
	OrderedChannel() {
		queue.push("first");
		queue.push("second");
	}

	optional<message_variant> receive() override {
		auto message = queue.pop();
		if (message == "first") {
			firstPopped.set_value();
			releaseFirst.wait();
		}
		return message ? std::make_optional<message_variant>(std::move(*message)) : nullopt;
	}

	optional<message_variant> peek() override { return nullopt; }
	size_t availableAmount() const override { return queue.size(); }

	std::promise<void> firstPopped;
	std::future<void> releaseFirst;

private:
	impl::Queue<string> queue;
};

int main() {
	OrderedChannel channel;
	channel.triggerOpen();
	std::vector<string> received;
	channel.messageCallback = [&channel, &received](message_variant message) {
		received.push_back(std::get<string>(std::move(message)));
		if (received.back() == "first") {
			channel.flushPendingMessages();
			received.push_back("first callback returned");
		}
	};

	std::promise<void> release;
	channel.releaseFirst = release.get_future();
	auto firstPopped = channel.firstPopped.get_future();
	auto registration = std::async(std::launch::async, [&channel] { channel.flushPendingMessages(); });
	firstPopped.wait();
	channel.triggerAvailable(1);
	release.set_value();
	registration.get();

	if (received != std::vector<string>{"first", "first callback returned", "second"}) {
		std::cerr << "Concurrent or reentrant receive flushes reordered an ordered channel's messages\n";
		return 1;
	}
}
