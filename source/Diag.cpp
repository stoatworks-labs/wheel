#include "Diag.h"

#include <cstdlib>
#include <ctime>
#include <fstream>
#include <mutex>

#if defined( _WIN32 )
	#include <windows.h>
#else
	#include <sys/stat.h>
	#include <sys/types.h>
#endif

namespace wheel::diag
{
namespace
{
constexpr const char* kAppName = "wheel";

std::mutex g_mutex;
std::string g_directory;
std::string g_path;
bool g_ready     = false;
bool g_announced = false;//the folder made and the "plugin loaded" line written

std::string environmentVariable( const char* name )
{
	const char* value = std::getenv( name );
	return value ? std::string( value ) : std::string();
}

std::string homeDirectory()
{
#if defined( _WIN32 )
	std::string local = environmentVariable( "LOCALAPPDATA" );
	if( !local.empty() )
		return local;
	return environmentVariable( "USERPROFILE" );
#else
	return environmentVariable( "HOME" );
#endif
}

/// Same locations the rest of the fleet uses, so one folder holds everything.
std::string logDirectory()
{
	const std::string override_ = environmentVariable( "WHEEL_LOG_DIR" );
	if( !override_.empty() )
		return override_;

	const std::string home = homeDirectory();
#if defined( _WIN32 )
	return home + "\\" + kAppName + "\\logs";
#elif defined( __APPLE__ )
	return home + "/Library/Logs/" + kAppName;
#else
	const std::string state = environmentVariable( "XDG_STATE_HOME" );
	return ( state.empty() ? home + "/.local/state" : state ) + "/" + kAppName + "/logs";
#endif
}

void createDirectories( const std::string& path )
{
#if defined( _WIN32 )
	std::string partial;
	for( char c : path )
	{
		partial += c;
		if( c == '\\' || c == '/' )
			CreateDirectoryA( partial.c_str(), nullptr );
	}
	CreateDirectoryA( path.c_str(), nullptr );
#else
	//mkdir(2) on every prefix, rather than `mkdir -p` through std::system:
	//a shell is a fork and an exec (milliseconds), and a quote in $HOME broke
	//the command outright.
	std::string partial;
	for( size_t i = 0; i < path.size(); ++i )
	{
		partial += path[ i ];
		if( path[ i ] == '/' && partial.size() > 1 )
			(void)::mkdir( partial.c_str(), 0755 );
	}
	(void)::mkdir( path.c_str(), 0755 );
#endif
}

std::string timestamp( const char* format )
{
	const std::time_t now = std::time( nullptr );
	std::tm local {};
#if defined( _WIN32 )
	localtime_s( &local, &now );
#else
	localtime_r( &now, &local );
#endif
	char buffer[ 64 ] {};
	std::strftime( buffer, sizeof( buffer ), format, &local );
	return buffer;
}

void line( std::ofstream& file, const char* level, const std::string& message )
{
	file << timestamp( "%Y-%m-%dT%H:%M:%S" ) << " " << level << " " << kAppName << ": " << message
		 << std::endl;
}

void write( const char* level, const std::string& message )
{
	std::lock_guard<std::mutex> lock( g_mutex );
	if( !g_ready )
		return;

	//The file's name, its folder and the line init() used to write, on the
	//first line logged rather than in the constructor. See Diag.h. Even the
	//date stamp waits: the first localtime_r of a process reads the zone
	//file.
	if( !g_announced )
	{
		createDirectories( g_directory );
#if defined( _WIN32 )
		g_path = g_directory + "\\" + kAppName + "." + timestamp( "%Y-%m-%d" ) + ".log";
#else
		g_path = g_directory + "/" + kAppName + "." + timestamp( "%Y-%m-%d" ) + ".log";
#endif
	}

	// Opened and closed per line rather than held open. An effect logs a
	// handful of lines per session, and a plugin holding a file handle open
	// for the life of the host is a worse trade than the open() cost. It also
	// means nothing is buffered when the host exits.
	std::ofstream file( g_path, std::ios::app );
	if( !file )
		return;
	if( !g_announced )
	{
		g_announced = true;
		line( file, "INFO ", std::string( "plugin loaded build=" ) + __DATE__ + " " + __TIME__ );
	}
	line( file, level, message );
}
} // namespace

void init()
{
	std::lock_guard<std::mutex> lock( g_mutex );
	if( g_ready )
		return;

	//Strings and getenv only: nothing here touches the disk.
	g_directory = logDirectory();
	g_ready     = true;
}

void info( const std::string& message )
{
	write( "INFO ", message );
}

void warn( const std::string& message )
{
	write( "WARN ", message );
}

void error( const std::string& message )
{
	write( "ERROR", message );
}

std::string logPath()
{
	std::lock_guard<std::mutex> lock( g_mutex );
	return g_path;
}

} // namespace wheel::diag
