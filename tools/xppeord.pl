#!/usr/bin/perl
# xppeord.pl ORDFILE IMAGE: the exports of a finished 32-bit DLL given the numbers of ORDFILE ("ORDINAL TAB NAME",
# sdk/defs/sp1), those that are not in it the numbers after the last. For the DLLs of the CD of XP SP3 that are taken as
# they are (build/make-wow64x86.sh): SP3's linker numbered msvcrt.dll and ddraw.dll by the alphabet again, and no number
# of SP1 may move. Nothing in the image but the two tables of numbers changes (and its checksum): the table of
# addresses is put in the new order, and each name refers to its new place. Refuses an image that would need more room.
use strict; use warnings;
my ($of, $img) = @ARGV; die "usage: xppeord.pl ORDFILE IMAGE\n" unless defined $img;
open(my $f, '<', $of) or die "xppeord: $of: $!\n"; my %o; my $max = 0;
while (<$f>) { s/[\r\n]//g; my ($n, $s) = split /\t/; next unless defined $s; $o{$s} = $n; $max = $n if $n > $max; } close $f;
open($f, '<:raw', $img) or die "xppeord: $img: $!\n"; my $b = do { local $/; <$f> }; close $f;
my $pe = unpack('V', substr($b, 60, 4)); die "xppeord: $img: no PE image\n" unless substr($b, $pe, 4) eq "PE\0\0";
my ($ns, $oh) = (unpack('v', substr($b, $pe + 6, 2)), unpack('v', substr($b, $pe + 20, 2)));
die "xppeord: $img: not a 32-bit image\n" unless unpack('v', substr($b, $pe + 24, 2)) == 0x10b;
my @s = map { [unpack('V4', substr($b, $pe + 24 + $oh + 40 * $_ + 8, 16))] } 0 .. $ns - 1;   # (size, address, raw size, raw offset)
sub off { my $r = shift; for (@s) { return $r - $_->[1] + $_->[3] if $r >= $_->[1] && $r < $_->[1] + $_->[2]; } die "xppeord: $img: address $r is in no section\n"; }
my $e = off(unpack('V', substr($b, $pe + 24 + 96, 4)));
my ($base, $nf, $nn, $af, $an, $ao) = unpack('V6', substr($b, $e + 16, 24)); ($af, $an, $ao) = map { off($_) } $af, $an, $ao;
my @a = unpack("V$nf", substr($b, $af, 4 * $nf)); my @i = unpack("v$nn", substr($b, $ao, 2 * $nn));
my @n = map { my $p = off($_); substr($b, $p, index($b, "\0", $p) - $p) } unpack("V$nn", substr($b, $an, 4 * $nn));
my (@na, @ni, %by, %got);
for my $k (0 .. $nn - 1) {
    my $num = exists $o{$n[$k]} ? $o{$n[$k]} : ++$max; $got{$n[$k]} = 1; $by{$i[$k]} = 1;
    my $x = $num - $base; die "xppeord: $img: no room for number $num ($n[$k])\n" if $x < 0 || $x >= $nf;
    die "xppeord: $img: number $num twice\n" if defined $na[$x] && $na[$x] != $a[$i[$k]];
    $na[$x] = $a[$i[$k]]; $ni[$k] = $x;
}
my @lost = grep { !$got{$_} } sort keys %o; die "xppeord: $img: no export @lost\n" if @lost;
# (those without a name keep their numbers)
for my $x (0 .. $nf - 1) { next if $by{$x} || !$a[$x]; die "xppeord: $img: the nameless " . ($x + $base) . " is in the way\n" if defined $na[$x]; $na[$x] = $a[$x]; }
my $c = grep { $ni[$_] != $i[$_] } 0 .. $nn - 1;
substr($b, $af, 4 * $nf) = pack("V$nf", map { $_ || 0 } @na[0 .. $nf - 1]); substr($b, $ao, 2 * $nn) = pack("v$nn", @ni);
substr($b, $pe + 88, 4) = "\0\0\0\0"; my $l = length $b; my $t = 0;
for my $w (unpack('v*', $l & 1 ? "$b\0" : $b)) { $t += $w; $t = ($t & 0xffff) + ($t >> 16); }
$t = ($t & 0xffff) + ($t >> 16); substr($b, $pe + 88, 4) = pack('V', $t + $l);
open($f, '>:raw', $img) or die "xppeord: $img: $!\n"; print $f $b; close $f or die "xppeord: $img: $!\n";
print "   $img: $c exports numbered as in SP1\n";
