#!/usr/bin/perl
# srclibs.pl DIR...: the names of the libraries the sources files of a component name, one a line, in small
# letters and sorted. For the cache of build/make-xplib.sh, which builds a component again when a library it
# links was built again.
#
# DIR... are the directories of one component: that of the tree and those of the port laid over it. Read are
# the files "sources" and "sources.inc" of each and of its two parent directories, as the cache always did, and
# every file those name with !include, to four levels: a sources file of the C run-time names its libraries
# in ..\sources.nt, others in common.inc, daytona.inc, sources.all. Until 2026-12-31 the included files were
# not read, and msvcrt.dll was "cached" after the exception handling library it links had been built again.
#
# A path of an !include is that of the component's directory (nmake runs there); it is looked for under every
# DIR, without regard to the case of its letters. A path with a macro in it is not followed.
use strict;

my (%seen, %libs);

# The file REL names under BASE, whatever the case of its letters; undef if there is none.
sub locate {
    my ($base, $rel) = @_;
    my $path = $base;
    for my $part (split m{/+}, $rel) {
        next if $part eq '' || $part eq '.';
        if ($part eq '..') { $path =~ s{/[^/]+$}{} or return undef; next }
        if (-e "$path/$part") { $path = "$path/$part"; next }
        opendir(my $d, $path) or return undef;
        my ($hit) = grep { lc $_ eq lc $part } readdir $d;
        closedir $d;
        return undef unless defined $hit;
        $path = "$path/$hit";
    }
    return -f $path ? $path : undef;
}

sub scan {
    my ($file, $level) = @_;
    return if $seen{$file}++;
    open(my $h, '<', $file) or return;
    while (my $line = <$h>) {
        $line =~ s/\r?\n$//;
        next if $line =~ /^\s*#/;
        $libs{lc $1} = 1 while $line =~ /([A-Za-z0-9_.+-]+\.lib)/gi;
        next unless $level < 4 && $line =~ /^\s*!\s*include\s+"?([^"\s]+)"?/i;
        my $rel = $1;
        next if $rel =~ /\$/;
        $rel =~ tr{\\}{/};
        for my $dir (@ARGV) {
            my $inc = locate($dir, $rel);
            scan($inc, $level + 1) if defined $inc;
        }
    }
    close $h;
}

for my $dir (@ARGV) {
    my $up = $dir;
    for (1 .. 3) {
        for my $name ('sources', 'sources.inc') {
            scan("$up/$name", 0) if -f "$up/$name";
        }
        $up =~ s{/[^/]+$}{} or last;
    }
}

print "$_\n" for sort keys %libs;
