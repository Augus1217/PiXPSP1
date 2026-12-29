#!/usr/bin/perl
# For an x86 import library of a DLL that is not built: a stub source with a function for each export of the .def, those of the
# lists with the size of their arguments (what a caller names _Name@16), and the .def without internal names, for "lib -def" with
# the object of the stub: lib takes the names from it.
#   xpx86size.pl NAME IN.def OUT.def OUT.c LIST...      LIST: lines "NAME FUNCTION BYTES"; prints how many have a size
use strict; use warnings;
my ($n, $in, $od, $oc, @l) = @ARGV; my %a;
for my $f (@l) { open(my $h, "<", $f) or next; while (<$h>) { $a{$2} = $3 if /^(\S+)\s+(\S+)\s+(\d+)/ && lc $1 eq lc $n } }
open(my $i, "<", $in) or die "$in: $!\n"; open(my $d, ">", $od) or die; open(my $c, ">", $oc) or die;
my ($on, $k, %seen) = (0, 0);
while (<$i>) {
    s/[\r\n]+$//; s/;.*//;
    if (!$on) { $on = 1 if s/^\s*EXPORTS\b//i; print $d "$_\n" if !$on; next unless $on; print $d "EXPORTS\n"; next unless /\S/ }
    next unless /^\s*"?([^\s"=]+)"?(\s*=\s*\S+)?(.*)$/;
    my ($x, $r) = ($1, $3); next if $x =~ /[?@]/ || $seen{$x}++;       # (a C++ name: no caller of this library)
    print $d "    $x$r\n";
    if ($r =~ /\bDATA\b/i) { print $c "int $x;\n" }
    elsif (defined $a{$x}) { $k++; print $c "int __stdcall $x(", ($a{$x} ? join(", ", map { "int a$_" } 1 .. $a{$x} / 4) : "void"), ") { return 0; }\n" }
    else { print $c "int __cdecl $x(void) { return 0; }\n" }
}
print "$k\n";
