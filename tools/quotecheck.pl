#!/usr/bin/perl
# quotecheck.pl [FILE...]: the scripts of the build that run a script in the container as one single-quoted
# argument (docker run ... bash -c ' ... '), checked for an apostrophe inside it. One ends the quotation: the
# container runs the script cut there, and the outer shell runs the rest on the build machine until something
# stops it (2026-12-30: a comment with "Microsoft's" in build/make-xplib.sh, and every component "built" with
# no failure and no output). bash -n sees an odd number of them only. Without arguments: every .sh under
# build, tools and scripts. Prints FILE:LINE for each and ends with 1 if there is any.
use strict; use warnings;
my @f = @ARGV; if (!@f) { chomp(my $r = `git rev-parse --show-toplevel 2>/dev/null`); $r ||= '.';
    @f = grep { -f } split /\n/, `cd "$r" && git ls-files -co --exclude-standard 'build/*.sh' 'build/**/*.sh' 'tools/*.sh' 'tools/**/*.sh' 'scripts/*.sh' 'scripts/**/*.sh'`; $_ = "$r/$_" for @f; }
my $bad = 0;
for my $f (@f) {
    open my $h, '<', $f or next; my ($in, $n, $q) = (0, 0, 0);
    while (my $l = <$h>) { $n++;
        if (!$in) { if ($l =~ /(?:^|\s)-l?c\s+'\s*$/) { $in = $n; $q = 1 } next }    # the opening: ... bash -c '
        # Inside the block the line is read as the shell reads it. An apostrophe that ends the quotation is
        # meant when the block ends there, or when a piece of the outer script follows ('"$NAME"', '$NAME',
        # '\'') and the quotation begins again. It is a mistake when it stands in a comment of the inner
        # script, or when a letter or digit follows it ("Microsoft's").
        my $comment = ($q && $l =~ /^\s*#/);
        my @c = split //, $l; my $dq = 0;
        for (my $i = 0; $i < @c; $i++) {
            my $ch = $c[$i];
            if ($q) {
                next unless $ch eq "'";
                my $next = $c[$i + 1] // "\n";
                if ($comment || $next =~ /[A-Za-z0-9]/) {
                    print "$f:$n: an apostrophe inside the quoted script that begins at line $in\n"; $bad++; last;
                }
                $q = 0;
            } elsif ($dq) { $dq = 0 if $ch eq '"'; $i++ if $ch eq '\\' }
            elsif ($ch eq '"') { $dq = 1 }
            elsif ($ch eq '\\') { $i++ }
            elsif ($ch eq "'") { $q = 1 }
        }
        $in = 0 if !$q && !$dq;         # the line ended outside the quotation: the block is over
    }
    close $h;
}
exit($bad ? 1 : 0);
