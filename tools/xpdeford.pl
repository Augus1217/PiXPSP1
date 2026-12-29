#!/usr/bin/perl
# xpdeford.pl ORDFILE DEFFILE [OBJECT OR LIBRARY...]: give the exports a .def names without a number the ordinals of ORDFILE ("ORDINAL
# TAB NAME", sdk/defs/sp1, made by scripts/sp3/ordpin.py from the DLL of the XP SP1 CD), and those that are not in
# it the numbers after the last. So a function added to ntdll or kernel32 moves none of the others.
# Says which names of ORDFILE the .def lacks.
# A C++ name has @ in it, and is written another way for each processor (QAE, QAA, QEAA; PBD, PEBD): the same function.
use strict; use warnings;
my ($of, $df, @objs) = @ARGV; my (%o, %seen); my $max = 0;
open(my $f, '<', $of) or die "xpdeford: $of: $!\n";
while (<$f>) { s/[\r\n]//g; my ($n, $s) = split /\t/; next unless defined $s; $o{$s} = $n; $max = $n if $n > $max; } close $f;
my $NAME = qr/\?[^\s=]+|[^\s=@]+/;
sub plain { my $n = shift; $n =~ s/(?<=[A-Z\@])E(?=[ABQ])//g; $n =~ s/(\@\@[A-Z][AB])E/$1A/; $n =~ s/_K/I/g; $n }
my %p; push @{$p{plain($_)}}, $_ for grep { /^\?/ } keys %o;
open($f, '<', $df) or die "xpdeford: $df: $!\n"; my @l = <$f>; close $f;
my ($in, @new, @out) = (0);
# (and after the numbers the .def gives itself, uxtheme's exports without a name)
my %by; for (@l) { (my $c = $_) =~ s/;.*//; next unless $c =~ /^\s*($NAME).*?\s\@\s*(\d+)/; $by{$2} = $1; $max = $2 if $2 > $max; }
# (a number the .def gives to another function is that one's)
for my $n (keys %o) { my $b = $by{$o{$n}}; if (defined $b && $b ne $n) { print "   ordinal $o{$n} of $n is given to $b\n"; delete $o{$n}; } }
for (@l) {
    s/[\r\n]//g; my $line = $_; (my $c = $line) =~ s/;.*//;
    if ($c =~ /^\s*EXPORTS\b/i) { $in = 1; push @out, $line; next; }
    if (!$in || $c !~ /^\s*($NAME)/ || $c =~ /\s@\s*\d+/) { $seen{$1} = 1 if $in && $c =~ /^\s*($NAME)/; push @out, $line; next; }
    my $n = $1; next if $seen{$n}++;
    my $k = $n; $k = $1 if !exists $o{$k} && $k =~ /^_?(\w+)\@\d+$/ && exists $o{$1};
    if (!exists $o{$k} && $k =~ /^\?/) { my $q = $p{plain($k)}; $k = $q->[0] if $q && @$q == 1; }
    $seen{$k} = 1;
    # (NAME [= INTERNAL] @ORDINAL [NONAME] [PRIVATE] [DATA]: the number before the words)
    $c =~ s/\s+$//; my $tail = ''; $tail = " $1$tail" while $c =~ s/\s+(PRIVATE|DATA|CONSTANT|NONAME)$//i;
    if (exists $o{$k}) { push @out, "$c \@$o{$k}$tail"; } else { push @new, [$n, $c, $tail]; push @out, undef; }
}
my %num; $num{$_->[0]} = ++$max for sort { $a->[0] cmp $b->[0] } @new;
@out = map { defined $_ ? $_ : do { my $x = shift @new; "$x->[1] \@$num{$x->[0]}$x->[2]" } } @out;
# (a C++ function the source itself exports, __declspec(dllexport) and not the .def, CLexer of adsldpc: found in the
# objects and libraries named after the .def, and given its number there too)
my @c = grep { /^\?/ && !$seen{$_} } sort keys %o;
if (@c && @objs) {
    my %e;
    for my $l (@objs) { open(my $h, '<:raw', $l) or next; local $/; my $d = <$h>; $e{plain($1)} = $1 while $d =~ /[-\/]export:"?(\?[^\s,"]+)/gi; }
    for my $n (@c) { my $x = $e{plain($n)} or next; push @out, "        $x \@$o{$n}"; $seen{$n} = 1; }
}
open($f, '>', $df) or die "xpdeford: $df: $!\n"; print $f "$_\n" for @out; close $f;
my @no = grep { !$seen{$_} } sort keys %o;
print "   ordinals of SP1 for $df" . (@no ? "; the .def lacks: @no" : '') . "\n" if @no;
