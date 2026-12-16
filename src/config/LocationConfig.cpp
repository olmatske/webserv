#include "LocationConfig.hpp"

//--------------------------------------OCF----------------------------------------------------------//

LocationConfig::LocationConfig( void ) :
_location( "" ),
_root( "" ),
_index( ),
_allowedMethods( ),
_autoindex( false ),
_returnCode( 0 ),
_returnPage( "" ),
_uploadStore( "" ),
_cgi( ),
_clientMaxBodySize( 0 ),
_hasClientMaxBodySize( false )
{
}

LocationConfig::LocationConfig( const LocationConfig& other ) :
_location( other._location ),
_root( other._root ),
_index( other._index ),
_allowedMethods( other._allowedMethods ),
_autoindex( other._autoindex ),
_returnCode( other._returnCode ),
_returnPage( other._returnPage ),
_uploadStore( other._uploadStore ),
_cgi( other._cgi ),
_clientMaxBodySize( other._clientMaxBodySize ),
_hasClientMaxBodySize( other._hasClientMaxBodySize )
{
}

LocationConfig& LocationConfig::operator=( const LocationConfig& other )
{
	if (this != &other)
	{
		this->_location = other._location;
		this->_root = other._root;
		this->_index = other._index;
		this->_allowedMethods = other._allowedMethods;
		this->_autoindex = other._autoindex;
		this->_returnCode = other._returnCode;
		this->_returnPage = other._returnPage;
		this->_uploadStore = other._uploadStore;
		this->_cgi = other._cgi;
		this->_clientMaxBodySize = other._clientMaxBodySize;
		this->_hasClientMaxBodySize = other._hasClientMaxBodySize;
	}
	return (*this);
}

LocationConfig::~LocationConfig( void )
{
}

//--------------------------------------setters------------------------------------------------------//

void	LocationConfig::setLocation( const std::string& location )
{
	this->_location = location;
}

void	LocationConfig::setRoot( const std::string& root )
{
	this->_root = root;
}

void	LocationConfig::addIndex( const std::string& index )
{
	this->_index.push_back( index );
}

void	LocationConfig::addAllowedMethods( const std::string& allowedMethods )
{
	this->_allowedMethods.insert( allowedMethods );
}

void	LocationConfig::setAutoindex( bool on )
{
	this->_autoindex = on;
}

void	LocationConfig::setReturnCode( int returnCode )
{
	this->_returnCode = returnCode;
}

void	LocationConfig::setReturnPage( const std::string& returnPage )
{
	this->_returnPage = returnPage;
}

void	LocationConfig::setUploadStore( const std::string& path )
{
	this->_uploadStore = path;
}

void	LocationConfig::setCgi( const std::string& extension, const std::string& path )
{
	this->_cgi[extension] = path;
}

void	LocationConfig::setClientMaxBodySize( std::size_t bytes )
{
	this->_hasClientMaxBodySize = true;
	this->_clientMaxBodySize = bytes;
}

//--------------------------------------getters------------------------------------------------------//

const std::string& LocationConfig::getLocation( void ) const
{
	return (this->_location);
}

const std::string& LocationConfig::getRoot( void ) const
{
	return (this->_root);
}

const std::vector<std::string>& LocationConfig::getIndex( void ) const
{
	return (this->_index);
}

const std::set<std::string>& LocationConfig::getAllowedMethods( void ) const
{
	return (this->_allowedMethods);
}

bool LocationConfig::getAutoindex( void ) const
{
	return (this->_autoindex);
}

int LocationConfig::getReturnCode( void ) const
{
	return (this->_returnCode);
}

const std::string& LocationConfig::getReturnPage( void ) const
{
	return (this->_returnPage);
}

const std::string& LocationConfig::getUploadStore( void ) const
{
	return (this->_uploadStore);
}

const std::map<std::string, std::string>& LocationConfig::getCgi( void ) const
{
	return (this->_cgi);
}

std::size_t LocationConfig::getClientMaxBodySize ( void ) const
{
	return (this->_clientMaxBodySize);
}

bool LocationConfig::isMethodAllowed( const std::string& method ) const
{
	if (this->_allowedMethods.empty())
		return (true);
	else if (this->_allowedMethods.count(method) == 1)
		return (true);
	return (false);
}

bool LocationConfig::hasReturnCode( void ) const
{
	if (this->_returnCode >= 100 && this->_returnCode <= 599)
		return (true);
	return (false);
}

bool LocationConfig::hasUploadStore( void ) const
{
	if (this->_uploadStore.empty())
		return (false);
	return (true);
}

bool LocationConfig::isCgi( const std::string& extension ) const
{
	if (this->_cgi.count(extension) == 1)
		return (true);
	return (false);
}

std::string LocationConfig::getCgiPath( const std::string& extension ) const
{
	std::map<std::string, std::string>::const_iterator	i;

	i = this->_cgi.find(extension);
	if (i != this->_cgi.end())
		return (i->second);
	return ("");
}

bool LocationConfig::hasClientMaxBodySize ( void ) const
{
	if (this->_hasClientMaxBodySize == true)
		return (true);
	return (false);
}