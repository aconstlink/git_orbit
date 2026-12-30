#pragma once

#if defined( _WIN32 ) && defined( ORBIT_CORE_EXPORT )
#define ORBIT_CORE_API __declspec( dllexport )
#elif defined( _WIN32 ) && defined( ORBIT_CORE_IMPORT )
#define ORBIT_CORE_API __declspec( dllimport )
#else
#define ORBIT_CORE_API
#endif
