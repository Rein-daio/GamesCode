#pragma once

#include <vector>
#include <string>
#include <sstream>

// 譁・ｭ怜・蛻・牡
inline std::vector<std::string> split(std::string str, char del)
{
	std::vector<std::string> out;
	std::stringstream ss(str);
	std::string buf;
	while (std::getline(ss, buf, del))
	{
		out.push_back(buf);
	}

	return out;
}
