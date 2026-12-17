#ifndef CONFIG_HPP
# define CONFIG_HPP

# include "ServerConfig.hpp"
# include <string>
# include <vector>

class Config
{
	private:

	std::vector<ServerConfig>	_servers;

	public:

	Config( void );
	Config( const Config& other );
	Config& operator=( const Config& other );
	~Config( void );

	//getters
	const std::vector<ServerConfig>&	getServers( void ) const;	// -> ombilica, olmatske
	
	void	parse( const std::string& filePath );
};

#endif
