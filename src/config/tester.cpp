#include "LocationConfig.hpp"

int main( void )
{
	LocationConfig empty;

	std::cout << "at start:" << std::endl;
	std::cout << "location: " << empty.getLocation() << std::endl;
	std::cout << "root: " << empty.getRoot() << std::endl;
	std::cout << "autoindex: " << empty.getAutoindex() << std::endl;
	std::cout << "return code: " << empty.getReturnCode() << std::endl;
	std::cout << "return Page: " << empty.getReturnPage() << std::endl;
	std::cout << "upload Store: " << empty.getUploadStore() << std::endl;
	std::cout << "clientMaxBodySize: " << empty.getClientMaxBodySize() << std::endl;

	LocationConfig config;

	config.setLocation("/uploads");
    config.setRoot("/var/www");
    config.setAutoindex(true);
    config.setReturnCode(302);
    config.setReturnPage("/new-page");
    config.setUploadStore("/tmp/uploads");
    config.setClientMaxBodySize(1024);

	std::cout << "with a set config:" << std::endl;
	std::cout << "location: " << config.getLocation() << std::endl;
	std::cout << "root: " << config.getRoot() << std::endl;
	std::cout << "autoindex: " << config.getAutoindex() << std::endl;
	std::cout << "return code: " << config.getReturnCode() << std::endl;
	std::cout << "return Page: " << config.getReturnPage() << std::endl;
	std::cout << "upload Store: " << config.getUploadStore() << std::endl;
	std::cout << "clientMaxBodySize: " << config.getClientMaxBodySize() << std::endl;
}
