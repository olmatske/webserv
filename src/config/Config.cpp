#include "Config.hpp"
#include <fstream>
#include <stdexcept>
#include <cctype>

//--------------------------------------OCF----------------------------------------------------------//

Config::Config( void ) :
_servers( )
{
}

Config::Config( const Config& other ) :
_servers( other._servers )
{
}

Config& Config::operator=( const Config& other )
{
	if (this != &other)
		this->_servers = other._servers;
	return (*this);
}

Config::~Config( void )
{
}

//--------------------------------------getters------------------------------------------------------//

const std::vector<ServerConfig>& Config::getServers( void ) const
{
	return (this->_servers);
}

//--------------------------------------helpers------------------------------------------------------//

static std::vector<std::string> tokenizeConfigFile( const std::string& fileWithoutComments )
{
	std::vector<std::string>	tokens;
	std::string					currentWord;

	for (std::size_t i = 0; i < fileWithoutComments.size(); i++)
	{
		char c = fileWithoutComments[i];
	
		if(std::isspace(c) || c == '{' || c == '}' || c == ';')
		{
			if (!currentWord.empty())
			{
				tokens.push_back(currentWord);
				currentWord.clear();
			}
			if (c == '{' || c == '}' || c == ';')
			{
				currentWord = c;
				tokens.push_back(currentWord);
				currentWord.clear();
			}
		}
		else
			currentWord += c;
	}
	if (!currentWord.empty())
	{
		tokens.push_back(currentWord);
		currentWord.clear();
	}

	return (tokens);
}

static std::string readFile( const std::string& filePath )
{
	std::ifstream file(filePath);

	if (!file.is_open())
	{
		throw std::runtime_error( "failed to open config file. Check that the file exists and has valid permissions." );
	}

	std::string	line;
	std::string	fileWithoutComments;

	while (std::getline(file, line))
	{
		std::size_t pos = line.find( '#' );
		if (pos != std::string::npos)
			line.erase(pos);
		line += "\n";
		fileWithoutComments += line;
	}
	return (fileWithoutComments);
}

//--------------------------------------parsing------------------------------------------------------//

void Config::parse( const std::string& filePath )
{
	std::string	fileWithoutComments = readFile( filePath );
	std::vector<std::string> tokens = tokenizeConfigFile( fileWithoutComments );

	// for (std::size_t i = 0; i < tokens.size(); i++)
	// {
	// 	std::cout << i << " token: " << tokens[i] << std::endl; 
	// }

}
