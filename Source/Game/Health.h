#pragma once

#include <algorithm>

struct Health final
{
	explicit Health(int maximum = 100) noexcept
		: current(std::max(maximum, 0)), max(std::max(maximum, 0))
	{
	}

	void TakeDamage(int amount) noexcept
	{
		current = std::clamp(current - std::max(amount, 0), 0, max);
	}

	bool IsDead() const noexcept
	{
		return current == 0;
	}

	void Reset() noexcept
	{
		current = max;
	}

	int current;
	int max;
};
