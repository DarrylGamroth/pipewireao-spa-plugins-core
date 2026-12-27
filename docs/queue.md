# Bounded queue module

PipeWireAO SDK 5 includes the queue and discard sink. Load both from the same
SDK as the daemon. The standalone queue package targets the previous buffer ABI.
The module name, queue properties and discard SPA factory name are stable.
See the [native queue contract and configuration](https://github.com/DarrylGamroth/PipeWireAO/blob/0731fa21e2e3d9fb89e6048c26b1877b9be982ba/docs/queue.md).
Earlier releases remain available for applications pinned to the standalone queue.
