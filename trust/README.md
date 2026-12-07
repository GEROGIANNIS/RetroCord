# Certificate bundle

The initial trust.pem was assembled from the authoring distribution's Mozilla root certificates (150 certificates). Original recorded SHA-256: 714d457d580922dbf1d0be8bd35ba236a842b50b0072ae791582a19adef772a5. The repository did not record the exact original Mozilla database revision, so do not claim a fully reproducible initial trust snapshot or a reviewed Discord-only bundle.

The current replacement is the curl Mozilla extract; exact source URL, fetch time, certificate count and digest are recorded in provenance.txt. The bundle includes its upstream conversion timestamp and notices.

Certificate data derives from the Mozilla CA program and carries Mozilla Public License 2.0 notices. Builds include that license. Updates use the curl Mozilla extract over verified HTTPS on a trusted modern development machine, validate its published SHA-256 and PEM parsing, and record provenance in provenance.txt. The app itself never downloads trust updates or loads OS roots. Review certificate changes before distribution.

Source: https://curl.se/docs/caextract.html ; upstream Mozilla policy: https://www.mozilla.org/en-US/about/governance/policies/security-group/certs/ .
