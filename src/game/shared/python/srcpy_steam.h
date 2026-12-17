//====== Copyright © Sandern Corporation, All rights reserved. ===========//
//
// Purpose: 
//
// $Workfile:     $
// $Date:         $
// $NoKeywords: $
//=============================================================================//

#ifndef SRCPY_STEAM_H
#define SRCPY_STEAM_H

#ifdef _WIN32
#pragma once
#endif

#include "steam/steam_api.h"
#include "steam/isteammatchmaking.h"

#include "srcpy_boostpython.h"
#include <boost/python/object/make_instance.hpp>
#include <boost/python/object/pointer_holder.hpp>
#include <boost/static_assert.hpp>
#include <boost/type_traits/is_pointer.hpp>
#include <boost/type_traits/remove_cv.hpp>
#include <boost/type_traits/remove_pointer.hpp>

//-----------------------------------------------------------------------------
// Purpose: Result converter for returning Steam interface pointers
//          (ISteamUser *, ISteamFriends *, ...) to Python.
//
//          The default boost::python pointer converters (return_internal_reference,
//          reference_existing_object) look up the most derived type of a
//          polymorphic object using dynamic_cast and typeid(*p). Both read the
//          MSVC RTTI data stored in front of the object's vtable.
//
//          The Steam interfaces are implemented by steamclient.dll, so their
//          vtables are not ours. Under Proton/Wine they come from lsteamclient.dll,
//          which either has no RTTI at all (older Proton) or copies the vtables of
//          ISteamUser, ISteamFriends, ISteamUtils, ISteamUserStats, ISteamApps,
//          ISteamNetworking and ISteamClient into steamclient.dll memory without
//          the RTTI slot (newer Proton). typeid then fails with
//          "RuntimeError: Access violation - no RTTI data!".
//
//          The game never derives from these interfaces, so the static type is
//          the only type we need. This converter wraps the pointer as exactly that
//          registered Python class without ever touching the object's vtable.
//
//          Usage: bp::return_value_policy< return_steam_interface >()
//-----------------------------------------------------------------------------
namespace srcpy_steam_detail
{
	template< class T >
	struct make_steam_interface_instance
		: boost::python::objects::make_instance_impl< T, boost::python::objects::pointer_holder< T *, T >, make_steam_interface_instance< T > >
	{
		typedef boost::python::objects::pointer_holder< T *, T > holder_t;

		template< class Arg >
		static inline holder_t *construct( void *storage, PyObject *, Arg &x )
		{
			return new (storage) holder_t( x );
		}

		template< class Ptr >
		static inline PyTypeObject *get_class_object( Ptr const &x )
		{
			if( x == 0 )
				return 0; // Means "return None"
			// Static type only. Do not use typeid(*x), see above.
			return boost::python::converter::registered< T >::converters.get_class_object();
		}
	};

	template< class T >
	struct steam_interface_to_python
	{
		bool convertible() const { return true; }

		PyObject *operator()( T *p ) const
		{
			if( p == 0 )
				return boost::python::detail::none();
			return make_steam_interface_instance< T >::execute( p );
		}

#ifndef BOOST_PYTHON_NO_PY_SIGNATURES
		PyTypeObject const *get_pytype() const
		{
			return boost::python::converter::registered_pytype< T >::get_pytype();
		}
#endif // BOOST_PYTHON_NO_PY_SIGNATURES
	};
}

struct return_steam_interface
{
	template< class R >
	struct apply
	{
		BOOST_STATIC_ASSERT_MSG( boost::is_pointer< R >::value, "return_steam_interface requires a function returning a pointer" );
		typedef srcpy_steam_detail::steam_interface_to_python< typename boost::remove_cv< typename boost::remove_pointer< R >::type >::type > type;
	};
};

// Generic macros for callbacks in Python
#define PY_STEAM_CALLBACK_WRAPPER( name, dataclass ) \
class name##Callback \
{ \
public: \
	name##Callback() : m_Callback( this, &name##Callback::On##name##Internal ) \
	{ \
	} \
	virtual void On##name( dataclass *data ) \
	{ \
	} \
private: \
	STEAM_CALLBACK( name##Callback, On##name##Internal, dataclass, m_Callback ); \
}; \
void name##Callback::On##name##Internal( dataclass *data ) \
{ \
	On##name( data ); \
}

#define PY_STEAM_CALLRESULT_WRAPPER( name, dataclass ) \
class name##CallResult \
{ \
public: \
	name##CallResult( SteamAPICall_t steamapicall ) \
	{ \
		m_CallResult.Set( steamapicall, this, &name##CallResult::On##name##Internal ); \
	} \
	virtual void On##name( dataclass *data, bool iofailure ) \
	{ \
	} \
private: \
	void On##name##Internal( dataclass *data, bool bIOFailure ) \
	{ \
		On##name( data, bIOFailure ); \
	} \
	CCallResult<name##CallResult, dataclass> m_CallResult; \
};

// Wrapper functions Matchmaking
boost::python::tuple PyGetLobbyDataByIndex( CSteamID steamIDLobby, int iLobbyData );
bool PySendLobbyChatMsg( CSteamID steamIDLobby, const char *pvMsgBody );
boost::python::tuple PyGetLobbyChatEntry( CSteamID steamIDLobby, int iChatID, CSteamID *pSteamIDUser );

// Wrapper functions UserStats
boost::python::object PyGetStatFloat( const char *name );
boost::python::object PyGetStatInt( const char *name );

// Wrapper functions for GameServer
boost::python::object PySteamUser_GetAuthSessionTicket();
#ifndef CLIENT_DLL
boost::python::object PyGameServer_GetAuthSessionTicket();
#endif // CLIENT_DLL

// Wrapper functions Matchmaking Servers
class PySteamMatchmakingServerListResponse : public ISteamMatchmakingServerListResponse
{
public:
	virtual void PyServerResponded( int hRequest, int iServer ) {}
	virtual void PyServerFailedToRespond( int hRequest, int iServer ) {}
	virtual void PyRefreshComplete( int hRequest, EMatchMakingServerResponse response ) {}

private:
	// Server has responded ok with updated data
	virtual void ServerResponded( HServerListRequest hRequest, int iServer ) { PyServerResponded( (int)hRequest, iServer ); }

	// Server has failed to respond
	virtual void ServerFailedToRespond( HServerListRequest hRequest, int iServer ) { PyServerFailedToRespond( (int)hRequest, iServer ); }

	// A list refresh you had initiated is now 100% completed
	virtual void RefreshComplete( HServerListRequest hRequest, EMatchMakingServerResponse response ) { PyRefreshComplete( (int)hRequest, response ); }
};

class PySteamMatchmakingPingResponse : public ISteamMatchmakingPingResponse
{
public:
	void ServerResponded( gameserveritem_t &server ) {}
	void ServerFailedToRespond()  {}
};

class PySteamMatchmakingPlayersResponse : public ISteamMatchmakingPlayersResponse
{
public:
	void AddPlayerToList( const char *pchName, int nScore, float flTimePlayed ) {}
	void PlayersFailedToRespond() {}
	void PlayersRefreshComplete() {}
};

class PySteamMatchmakingRulesResponse : public ISteamMatchmakingRulesResponse
{
public:
	void RulesResponded( const char *pchRule, const char *pchValue ) {}
	void RulesFailedToRespond() {}
	void RulesRefreshComplete() {}
};

class pygameserveritem_t : public gameserveritem_t 
{
public:
	const char *GetGameDir() { return m_szGameDir; }
	const char *GetMap() { return m_szMap; }
	const char *GetGameDescription() { return m_szGameDescription; }
	const char *GetGameTags() { return m_szGameTags; }
};

class PySteamMatchmakingServers
{
public:
	int RequestInternetServerList( AppId_t iApp, boost::python::list filters, PySteamMatchmakingServerListResponse *pRequestServersResponse );
	int RequestLANServerList( AppId_t iApp, ISteamMatchmakingServerListResponse *pRequestServersResponse );
	int RequestFriendsServerList( AppId_t iApp, boost::python::list filters, ISteamMatchmakingServerListResponse *pRequestServersResponse );
	int RequestFavoritesServerList( AppId_t iApp, boost::python::list filters, ISteamMatchmakingServerListResponse *pRequestServersResponse );
	int RequestHistoryServerList( AppId_t iApp, boost::python::list filters, ISteamMatchmakingServerListResponse *pRequestServersResponse );
	int RequestSpectatorServerList( AppId_t iApp, boost::python::list filters, ISteamMatchmakingServerListResponse *pRequestServersResponse );

	void ReleaseRequest( int hServerListRequest );

	pygameserveritem_t GetServerDetails( int hRequest, int iServer );

	// --
	int PingServer( uint32 unIP, uint16 usPort, PySteamMatchmakingPingResponse *pRequestServersResponse ); 
	int PlayerDetails( uint32 unIP, uint16 usPort, PySteamMatchmakingPlayersResponse *pRequestServersResponse );
	HServerQuery ServerRules( uint32 unIP, uint16 usPort, PySteamMatchmakingRulesResponse *pRequestServersResponse ); 

	void CancelServerQuery( HServerQuery hServerQuery ); 
};

#endif // SRCPY_STEAM_H