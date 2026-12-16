#include "ServerConfig.hpp"
	
//--------------------------------------OCF----------------------------------------------------------//

ServerConfig::ServerConfig( void ) :
_listenHost( "0.0.0.0" ),
_listenPort( 0 ),
_serverNames( ),
_clientMaxBodySize( 1048576 ),
_errorPages( ),
_locations( )
{
}

ServerConfig::ServerConfig( const ServerConfig& other ) :
_listenHost( other._listenHost ),
_listenPort( other._listenPort ),
_serverNames( other._serverNames ),
_clientMaxBodySize( other._clientMaxBodySize ),
_errorPages( other._errorPages ),
_locations( other._locations )
{
}

ServerConfig& ServerConfig::operator=( const ServerConfig& other )
{
	if (this != &other)
	{
		this->_listenHost = other._listenHost;
		this->_listenPort = other._listenPort;
		this->_serverNames = other._serverNames;
		this->_clientMaxBodySize = other._clientMaxBodySize;
		this->_errorPages = other._errorPages;
		this->_locations = other._locations;
	}
	return (*this);
}

ServerConfig::~ServerConfig( void )
{
}

//--------------------------------------setters------------------------------------------------------//

void ServerConfig::setListenHost( const std::string& host )
{
	this->_listenHost = host;
}

void ServerConfig::setListenPort( int port )
{
	this->_listenPort = port;
}

void ServerConfig::addServerName( const std::string& name )
{
	this->_serverNames.push_back( name );
}

void ServerConfig::setClientMaxBodySize( std::size_t bytes )
{
	this->_clientMaxBodySize = bytes;
}

void ServerConfig::addErrorPage( int statusCode, const std::string& path )
{
	this->_errorPages[statusCode] = path;
}

void ServerConfig::addLocation( const LocationConfig& location )
{
	this->_locations.push_back( location );
}

//--------------------------------------getters------------------------------------------------------//

const std::string& ServerConfig::getListenHost( void ) const
{
	return(this->_listenHost);
}

int ServerConfig::getListenPort( void ) const
{
	return(this->_listenPort);
}

const std::vector<std::string>&	 ServerConfig::getServerNames( void ) const
{
	return(this->_serverNames);
}

std::size_t ServerConfig::getClientMaxBodySize( void ) const
{
	return(this->_clientMaxBodySize);
}

const std::map<int, std::string>& ServerConfig::getErrorPages( void ) const
{
	return(this->_errorPages);
}

const std::vector<LocationConfig>& ServerConfig::getLocations( void ) const
{
	return(this->_locations);
}

const LocationConfig* ServerConfig::matchLocation( const std::string& path ) const
{
	
}

std::string ServerConfig::getErrorPage( int statusCode ) const
{
	std::map<int, std::string>::const_iterator	i;

	i = this->_errorPages.find(statusCode);
	if (i != this->_errorPages.end())
		return (i->second);
	return ("");
}
