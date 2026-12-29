# Product builds continue to use Makefile.<platform>.
.PHONY: help upstream-fetch upstream-compare upstream-import upstream-diff upstream-merge upstream-verify upstream-test
help:
	@echo 'make upstream-{fetch,compare,import,diff,merge,test,verify}  (docs/upstream.md)'
	@echo 'Platform build: make -f Makefile.<platform>'
export FILE SOURCE ALLOW_DELETE FROM_INTEGRATION
upstream-fetch:
	git fetch --no-tags upstream refs/heads/master:refs/remotes/upstream/master
upstream-compare:
	@git diff --stat refs/remotes/upstream/master refs/heads/vendor/dev
upstream-import upstream-diff upstream-merge:
	@python3 scripts/upstream.py $(@:upstream-%=%)
upstream-test:
	@python3 tests/test_upstream.py
upstream-verify: upstream-test
	@test -z "$$(git ls-files -u)" || { echo '请先解决合并冲突'; exit 1; }
	@git diff --check main
	@$(MAKE) -f Makefile.guard check
