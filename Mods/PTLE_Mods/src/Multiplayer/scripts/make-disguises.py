# Writes gamemodes/PropHunt/disguises_data.h, prop hunt's disguises, from
# gamemodes/PropHunt/disguises.txt (see its top for the format) :
#     python -I scripts/make-disguises.py
import os, re, sys

HERE = os.path.dirname( os.path.abspath( __file__ ) )
FOLDER = os.path.join( HERE, "..", "gamemodes", "PropHunt" )
SOURCE = os.path.join( FOLDER, "disguises.txt" )
OUT = os.path.join( FOLDER, "disguises_data.h" )

def fail( line_number, why ):
    sys.exit( "disguises.txt, line %d : %s" % (line_number, why) )

entries = []   # (level CRC, level name, model CRC, scale, lift, movement, name)
level = None
for n, line in enumerate( open( SOURCE, encoding="utf-8" ), 1 ):
    line = line.split( "#", 1 )[0].strip()
    if not line:
        continue
    m = re.fullmatch( r"\[\s*(0x[0-9A-Fa-f]{1,8})\s+(.+?)\s*\]", line )
    if m:
        level = (int( m.group( 1 ), 16 ), m.group( 2 ))
        continue
    if not level:
        fail( n, "a disguise before any [level]" )
    m = re.fullmatch( r"(0x[0-9A-Fa-f]{1,8})\s+([0-9.]+)\s+(-?[0-9.]+)\s+(solid|pass)\s+(.+)", line )
    if not m:
        fail( n, "expected : model CRC, scale, lift, movement, name" )
    movement = m.group( 4 )
    name = m.group( 5 ).strip()
    if '"' in name or "\\" in name:
        fail( n, "no quotes or backslashes in a name" )
    entries.append( (level[0], level[1], int( m.group( 1 ), 16 ), float( m.group( 2 ) ), float( m.group( 3 ) ), movement, name) )

lines = [ "// Prop hunt's disguises : written by scripts/make-disguises.py from disguises.txt (don't edit by hand).",
          "// { level, model, scale, lift, passable, name }",
          "",
          "static const Disguise DISGUISES[] = {" ]
last = None
for level, level_name, model, scale, lift, movement, name in entries:
    if level != last:
        lines.append( "\t// %s" % level_name )
        last = level
    lines.append( '\t{ 0x%.8X, 0x%.8X, %.2fF, %.2fF, %s, "%s" },' % (level, model, scale, lift, str( movement == "pass" ).lower(), name) )
if not entries:
    lines.append( "\t{ 0, 0, 1.0F, 0.0F, false, 0 },   // (None yet : C++ needs one.)" )
lines.append( "};" )
lines.append( "static const int NUM_DISGUISES = %d;" % len( entries ) )
lines.append( "" )
open( OUT, "w", encoding="utf-8", newline="\r\n" ).write( "\n".join( lines ) )
print( "%d disguises in %d levels -> %s" % (len( entries ), len( { e[0] for e in entries } ), os.path.normpath( OUT )) )
