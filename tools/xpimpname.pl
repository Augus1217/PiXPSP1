#!/usr/bin/perl
# xpimpname.pl LIB DEF: in the import library the linker wrote of a DLL, make the exports DEF names without a number
# imports by name again. DEF is the .def as it was before tools/xpdeford.pl gave the names the ordinals of XP SP1:
# those are for the export table of the image alone, but the linker writes a library that imports the number for every
# export that has one. The programs and DLLs of XP import these functions by name.
# Each entry is a short import object: its type field has the kind of import in bits 0 to 1 and, in bits 2 to 4, how
# the name to look up is had from the symbol: 0 not at all (by number), 1 the symbol, 2 without the leading _, 3 also
# without what follows @ (_Name@8).
use strict; use warnings;
my ($lib, $def) = @ARGV; my (%name, $in);
open(my $f, '<', $def) or die "xpimpname: $def: $!\n";
while (<$f>) {
    s/[\r\n]//g; s/;.*//;
    if (/^\s*EXPORTS\b/i) { $in = 1; next; }
    next if !$in || !/^\s*(\?[^\s=]+|[^\s=@]+)/ || /\s@\s*\d+/;
    $name{$1} = 1;
}
close $f;
open($f, '+<:raw', $lib) or die "xpimpname: $lib: $!\n";
my $d = do { local $/; <$f> };
die "xpimpname: $lib is not a library\n" unless substr($d, 0, 8) eq "!<arch>\n";
my ($p, $done, @left) = (8, 0);
while ($p + 60 <= length $d) {
    my $n = substr($d, $p + 48, 10) + 0; my $o = $p + 60; $p = $o + $n + ($n & 1);
    next if $n < 20 || substr($d, $o, 4) ne "\0\0\xff\xff" || substr($d, $o + 4, 2) ne "\0\0";
    my $t = unpack('v', substr($d, $o + 18, 2)); next if ($t >> 2) & 7;
    my ($sym) = split /\0/, substr($d, $o + 20, $n - 20);
    my ($bare, $cut) = ($sym =~ /^[_@](.*)/s ? $1 : $sym); ($cut = $bare) =~ s/@.*//s;
    my $k = $name{$sym} ? 1 : $name{$bare} ? 2 : $sym !~ /^\?/ && $name{$cut} ? 3 : 0;
    if (!$k) { push @left, $sym; next; }
    substr($d, $o + 16, 4) = pack('vv', 0, ($t & 3) | $k << 2); $done++;
}
seek($f, 0, 0); print $f $d; close $f;
print "   $done exports numbered as in SP1 imported by name\n" if $done;
