#include "Config.hpp"
#include <iostream>
#include <exception>

int main( int argc, char **argv)
{
	std::string	configFile;

	if (argc == 1)
		configFile = "conf/default.conf";
	else if (argc == 2)
		configFile = argv[1];
	else
	{
		std::cerr << "Insert one .conf file or none for default.conf." << std::endl;
		return (1);
	}

	Config	config;

	try
	{
		config.parse(configFile);
	}
	catch (const std::exception& e)
	{
		std::cerr << "Error: " << e.what() << std::endl;
		return (1);
	}
	
	return (0);
}
