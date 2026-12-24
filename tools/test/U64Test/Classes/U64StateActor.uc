//=============================================================================
// U64StateActor -- state code, labels, latent Sleep and GotoState run from code offsets (the label table and the
// state frame) that the 64-bit port must leave where the compiler put them. Reports to U64Game.
//=============================================================================
class U64StateActor expands Info;

var int Stage;

// A state change inside a statement: the rest of the statement still runs, then the new state begins.
function int Jump()
{
	GotoState( 'Jumped', 'Here' );
	return 1;
}

auto state Running
{
Begin:
	Stage = 1;
	Sleep( 0.2 );
	Goto( 'Second' );
Second:
	Stage = 2;
	Stage = Stage + Jump() + Min( Len( "a text that moves the end of this code away from the new state's" ), 0 );
	Stage = 9;
}

state Jumped
{
Here:
	if( Stage == 3 )
		Stage = 4;
	GotoState( 'Finished' );
}

state Finished
{
Begin:
	if( Stage == 4 )
		Stage = 5;
	if( U64Game(Level.Game) != None )
		U64Game(Level.Game).StateDone( Stage == 5 );
}
