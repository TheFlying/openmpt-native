# Included by in-container.sh
install_program "$PWD/files"
rpmbuild -bb --define "_topdir $PWD/rpm" --define "program_version $VERSION" --define "program_revision $REVISION" --define "program_files $PWD/files" \
	source/native/packaging/rpm/openmpt-linux.spec
cp rpm/RPMS/*/*.rpm /out/
