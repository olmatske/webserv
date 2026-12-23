#include "HttpRequest.hpp"

//--------------------------------------OCF----------------------------------------------------------//

HttpRequest::HttpRequest( void ) :
_parseState( READING_REQUEST_LINE ),
_errorCode( 0 ),
_incomingBuffer( "" ),
_method( "" ),
_rawPath( "" ),
_path( "" ),
_queryString( "" ),
_httpVersion( "" ),
_httpHeaders( ),
_body( "" ),
_uploadedFiles( ),
_isChunked( false ),
_contentLength( 0 ),
_currentChunkSize( 0 ),
_keepAlive( false ),
_maxBodySize( 0 ),
_hasMaxBodySize( false )
{
}

HttpRequest::HttpRequest( const HttpRequest& other ) :
_parseState( other._parseState ),
_errorCode( other._errorCode ),
_incomingBuffer( other._incomingBuffer ),
_method( other._method ),
_rawPath( other._rawPath ),
_path( other._path ),
_queryString( other._queryString ),
_httpVersion( other._httpVersion ),
_httpHeaders( other._httpHeaders ),
_body( other._body ),
_uploadedFiles( other._uploadedFiles ),
_isChunked( other._isChunked ),
_contentLength( other._contentLength ),
_currentChunkSize( other._currentChunkSize ),
_keepAlive( other._keepAlive ),
_maxBodySize( other._maxBodySize ),
_hasMaxBodySize( other._hasMaxBodySize )
{
}

HttpRequest& HttpRequest::operator=( const HttpRequest& other )
{
	if (this != &other)
	{
		this->_parseState = other._parseState;
		this->_errorCode = other._errorCode;
		this->_incomingBuffer = other._incomingBuffer;
		this->_method = other._method;
		this->_rawPath = other._rawPath;
		this->_path = other._path;
		this->_queryString = other._queryString;
		this->_httpVersion = other._httpVersion;
		this->_httpHeaders = other._httpHeaders;
		this->_body = other._body;
		this->_uploadedFiles = other._uploadedFiles;
		this->_isChunked = other._isChunked;
		this->_contentLength = other._contentLength;
		this->_currentChunkSize = other._currentChunkSize;
		this->_keepAlive = other._keepAlive;
		this->_maxBodySize = other._maxBodySize;
		this->_hasMaxBodySize = other._hasMaxBodySize;
	}
	return (*this);
}

HttpRequest::~HttpRequest( void )
{
}

//--------------------------------------setters------------------------------------------------------//

// HttpRequest::ParseState HttpRequest::appendData( const std::string& data )
// {
// 	// append the new bytes to the _incomingBuffer
// 	//check for the new lines
// 	// smth inbetween
// 	// set to complete once whole request is present
// }

void HttpRequest::setMaxBodySize( std::size_t maxBodySize )
{
	this->_hasMaxBodySize = true;
	this->_maxBodySize = maxBodySize;
}

//--------------------------------------getters------------------------------------------------------//

HttpRequest::ParseState HttpRequest::getParseState( void ) const
{
	return ( this->_parseState );
}

bool HttpRequest::isComplete( void ) const
{
	if (this->_parseState == COMPLETE)
		return (true);
	return (false);
}

bool HttpRequest::hasError( void ) const
{
	if (this->_parseState == ERROR)
		return (true);
	return (false);
}

int HttpRequest::getErrorCode( void ) const
{
	return ( this->_errorCode );
}

void HttpRequest::reset( void )
{
	*this = HttpRequest(); // check if maxbodysize and hasmaxbodysize is ok to reset or should be kept
}

const std::string& HttpRequest::getMethod( void ) const
{
	return ( this->_method );
}

const std::string& HttpRequest::getRawPath( void ) const
{
	return ( this->_rawPath );
}

const std::string& HttpRequest::getPath( void ) const
{
	return ( this->_path );
}
const std::string& HttpRequest::getQueryString( void ) const
{
	return ( this->_queryString );
}

const std::string& HttpRequest::getHttpVersion( void ) const
{
	return ( this->_httpVersion );
}

const std::map<std::string, std::string>& HttpRequest::getHeaders( void ) const
{
	return ( this->_httpHeaders );
}

std::string HttpRequest::getHeader( const std::string& key ) const
{
	std::map<std::string, std::string>::const_iterator	i;

	i = this->_httpHeaders.find(key);
	if (i != this->_httpHeaders.end())
		return (i->second);
	return ("");
}

bool HttpRequest::hasHeader( const std::string& key ) const
{
	if (this->_httpHeaders.count(key) == 1)
		return (true);
	return (false);
}

const std::string& HttpRequest::getBody( void ) const
{
	return ( this->_body );
}

const std::vector<UploadedFile>& HttpRequest::getUploadedFiles( void ) const
{
	return ( this->_uploadedFiles );
}

bool HttpRequest::isKeepAlive( void ) const
{
	return ( this->_keepAlive );
}

