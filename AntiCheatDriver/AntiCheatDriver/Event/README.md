![Client Event Flow](architectures.png)

- **Callbacks**: Receive process, thread, file, registry and EPT events. Decide allow/block right away and collect behavior info.
- **Scanner Thread**: Checks whether the protected process's memory has changed and sends an event to the event queue.
- **Event Queue**: Merges callback fragments into a map entry.
- **Hash · Signature Thread**: Handles hashing, signature checks and file I/O.
- **Tree Create · Add · Delete**: Builds and updates a behavior-based tree from callback info.
