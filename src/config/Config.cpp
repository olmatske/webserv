#include "Config.hpp"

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

//--------------------------------------parsing------------------------------------------------------//

void Config::parse( const std::string& filePath )
{
	
}